#include "xbrz_lite.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/*
 * True single-pass Zenju 4xBRZ (with single-pass 2xBRZ fallback for huge textures).
 *
 * Two-stage architecture on the untouched 1x source grid:
 *   Stage 1: Global 2x2 vertex corner consensus across 4x4 neighborhoods so all
 *            four pixels meeting at a vertex agree on a single dominant diagonal.
 *   Stage 2: Per-pixel 4-rotation exact analytical 4x4 subpixel coverage synthesis
 *            (45-deg diagonal, 2:1 shallow, 1:2 steep, combined steep+shallow, and
 *            21% tip anti-aliasing for preserved sharp 90-degree corners).
 */

/* Little-endian GL_RGBA / GL_UNSIGNED_BYTE packing: R | (G<<8) | (B<<16) | (A<<24) */
static inline int px_r(uint32_t c) { return (int)(c & 0xFFu); }
static inline int px_g(uint32_t c) { return (int)((c >> 8) & 0xFFu); }
static inline int px_b(uint32_t c) { return (int)((c >> 16) & 0xFFu); }
static inline int px_a(uint32_t c) { return (int)((c >> 24) & 0xFFu); }

static inline uint32_t pack_rgba(int r, int g, int b, int a) {
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    if (a < 0) a = 0; else if (a > 255) a = 255;
    return (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) | ((uint32_t)a << 24);
}

/* Zenju xBRZ standard tuning parameters */
#define XBRZ_EQ_COLOR_TOL   30.0f
#define XBRZ_DOMINANT_RATIO 3.6f
#define XBRZ_STEEP_RATIO    2.2f

/* Corner blend states (2 bits per corner, 4 corners packed into 1 byte per pixel) */
enum {
    BLEND_NONE     = 0,
    BLEND_NORMAL   = 1,
    BLEND_DOMINANT = 2
};

/* Corner bit shifts within uint8_t blend mask */
#define SHIFT_TL 0u
#define SHIFT_TR 2u
#define SHIFT_BR 4u
#define SHIFT_BL 6u

static inline uint8_t get_corner(uint8_t mask, unsigned shift) {
    return (uint8_t)((mask >> shift) & 3u);
}

static inline void set_corner(uint8_t *mask, unsigned shift, uint8_t val) {
    *mask = (uint8_t)((*mask & ~(3u << shift)) | ((val & 3u) << shift));
}

/* Perceptual Euclidean BT.709 YCbCr + Alpha distance (Zenju ColorDistRGBA) */
static inline float color_dist(uint32_t c1, uint32_t c2) {
    if (c1 == c2) return 0.0f;

    int a1 = px_a(c1);
    int a2 = px_a(c2);
    if (a1 == 0 && a2 == 0) return 0.0f;

    float dr = (float)(px_r(c1) - px_r(c2));
    float dg = (float)(px_g(c1) - px_g(c2));
    float db = (float)(px_b(c1) - px_b(c2));

    /* BT.709 luma/chroma transform: kR=0.2126, kG=0.7152, kB=0.0722 */
    const float k_r = 0.2126f;
    const float k_g = 0.7152f;
    const float k_b = 0.0722f;
    const float scale_b = 0.5f / (1.0f - k_b);
    const float scale_r = 0.5f / (1.0f - k_r);

    float y  = k_r * dr + k_g * dg + k_b * db;
    float cb = scale_b * (db - y);
    float cr = scale_r * (dr - y);
    float d_rgb = sqrtf(y * y + cb * cb + cr * cr);

    if (a1 == 255 && a2 == 255) return d_rgb;

    float w1 = (float)a1 * (1.0f / 255.0f);
    float w2 = (float)a2 * (1.0f / 255.0f);
    return (w1 < w2) ? (w1 * d_rgb + 255.0f * (w2 - w1))
                     : (w2 * d_rgb + 255.0f * (w1 - w2));
}

static inline bool color_eq(uint32_t c1, uint32_t c2) {
    return color_dist(c1, c2) < XBRZ_EQ_COLOR_TOL;
}

/* Alpha-weighted blend: dst * (den - num)/den + src * num/den */
static inline uint32_t blend_px(uint32_t dst, uint32_t src, int num, int den) {
    if (dst == src || num <= 0) return dst;
    if (num >= den) return src;
    int inv = den - num;
    int ad = px_a(dst);
    int as = px_a(src);
    int ao = (ad * inv + as * num + (den >> 1)) / den;
    if (ao <= 0) return 0x00000000u;

    int wd = ad * inv;
    int ws = as * num;
    int wtot = wd + ws;
    if (wtot <= 0) return 0x00000000u;

    int r = (px_r(dst) * wd + px_r(src) * ws + (wtot >> 1)) / wtot;
    int g = (px_g(dst) * wd + px_g(src) * ws + (wtot >> 1)) / wtot;
    int b = (px_b(dst) * wd + px_b(src) * ws + (wtot >> 1)) / wtot;
    return pack_rgba(r, g, b, ao);
}

void xbrz_premultiply_rgba(uint32_t *rgba, int w, int h) {
    if (!rgba || w <= 0 || h <= 0) return;
    size_t count = (size_t)w * (size_t)h;
    for (size_t i = 0; i < count; i++) {
        uint32_t c = rgba[i];
        int a = px_a(c);
        if (a == 255) continue;
        if (a == 0) {
            rgba[i] = 0x00000000u;
        } else {
            int r = (px_r(c) * a + 127) / 255;
            int g = (px_g(c) * a + 127) / 255;
            int b = (px_b(c) * a + 127) / 255;
            rgba[i] = pack_rgba(r, g, b, a);
        }
    }
}

/*
 * Out-of-bounds sampler:
 * - Masked sprites (has_mask): outside the sprite bounds is transparent (0x00000000),
 *   so silhouette borders touching x=0 / y=0 / x=w-1 / y=h-1 bevel symmetrically
 *   without square clamp-extension ears (e.g. clock.spt octagon corners).
 * - Unmasked opaque sprites: clamp to edge so rectangular borders stay crisp.
 */
static inline uint32_t sample_src(const uint32_t *src, int w, int h, int x, int y, bool has_mask) {
    if (x < 0 || x >= w || y < 0 || y >= h) {
        if (has_mask) return 0x00000000u;
        if (x < 0) x = 0; else if (x >= w) x = w - 1;
        if (y < 0) y = 0; else if (y >= h) y = h - 1;
    }
    return src[y * w + x];
}

/* =========================================================================
 * Stage 1: Global 2x2 Vertex Corner Consensus
 * ========================================================================= */
static void compute_corner_blends(const uint32_t *src, int w, int h, bool has_mask, uint8_t *blend) {
    /*
     * Visit every vertex (x + 0.5, y + 0.5) touching [0..w-1] x [0..h-1]:
     *   a   b   c   d     (y - 1)
     *   e  [f] [g]  h     (y)
     *   i  [j] [k]  l     (y + 1)
     *   m   n   o   p     (y + 2)
     */
    for (int y = -1; y < h; y++) {
        for (int x = -1; x < w; x++) {
            uint32_t f = sample_src(src, w, h, x,     y,     has_mask);
            uint32_t g = sample_src(src, w, h, x + 1, y,     has_mask);
            uint32_t j = sample_src(src, w, h, x,     y + 1, has_mask);
            uint32_t k = sample_src(src, w, h, x + 1, y + 1, has_mask);

            if ((f == g && j == k) || (f == j && g == k)) continue;

            uint32_t b = sample_src(src, w, h, x,     y - 1, has_mask);
            uint32_t c = sample_src(src, w, h, x + 1, y - 1, has_mask);
            uint32_t e = sample_src(src, w, h, x - 1, y,     has_mask);
            uint32_t h_px = sample_src(src, w, h, x + 2, y,  has_mask);
            uint32_t i = sample_src(src, w, h, x - 1, y + 1, has_mask);
            uint32_t l = sample_src(src, w, h, x + 2, y + 1, has_mask);
            uint32_t n = sample_src(src, w, h, x,     y + 2, has_mask);
            uint32_t o = sample_src(src, w, h, x + 1, y + 2, has_mask);

            float jg = color_dist(i, f) + color_dist(f, c)
                     + color_dist(n, k) + color_dist(k, h_px)
                     + 4.0f * color_dist(j, g);
            float fk = color_dist(e, j) + color_dist(j, o)
                     + color_dist(b, g) + color_dist(g, l)
                     + 4.0f * color_dist(f, k);

            if (jg < fk) {
                uint8_t mode = (XBRZ_DOMINANT_RATIO * jg < fk) ? BLEND_DOMINANT : BLEND_NORMAL;
                if (f != g && f != j && x >= 0 && y >= 0) {
                    set_corner(&blend[y * w + x], SHIFT_BR, mode);
                }
                if (k != g && k != j && (x + 1) < w && (y + 1) < h) {
                    set_corner(&blend[(y + 1) * w + (x + 1)], SHIFT_TL, mode);
                }
            } else if (fk < jg) {
                uint8_t mode = (XBRZ_DOMINANT_RATIO * fk < jg) ? BLEND_DOMINANT : BLEND_NORMAL;
                if (g != f && g != k && (x + 1) < w && y >= 0) {
                    set_corner(&blend[y * w + (x + 1)], SHIFT_BL, mode);
                }
                if (j != f && j != k && x >= 0 && (y + 1) < h) {
                    set_corner(&blend[(y + 1) * w + x], SHIFT_TR, mode);
                }
            }
        }
    }
}

/* =========================================================================
 * Stage 2a: Exact Analytical 4xBRZ Subpixel Synthesis
 * ========================================================================= */
static inline void rot4_coords(int rot, int r, int c, int *oy, int *ox) {
    switch (rot) {
        case 0:  *oy = r;     *ox = c;     break; /* 0 deg:   active = BR */
        case 1:  *oy = c;     *ox = 3 - r; break; /* 90 CW:   active = BL */
        case 2:  *oy = 3 - r; *ox = 3 - c; break; /* 180 deg: active = TL */
        default: *oy = 3 - c; *ox = r;     break; /* 270 CW:  active = TR */
    }
}

static inline void blend4(uint32_t out[4][4], int rot, int r, int c, uint32_t px, int num, int den) {
    int oy, ox;
    rot4_coords(rot, r, c, &oy, &ox);
    out[oy][ox] = blend_px(out[oy][ox], px, num, den);
}

static inline void set4(uint32_t out[4][4], int rot, int r, int c, uint32_t px) {
    int oy, ox;
    rot4_coords(rot, r, c, &oy, &ox);
    out[oy][ox] = px;
}

static inline void blend_corner_4x(
        uint32_t b, uint32_t c, uint32_t d, uint32_t e, uint32_t f,
        uint32_t g, uint32_t h, uint32_t i,
        uint8_t tr, uint8_t br, uint8_t bl,
        int rot, uint32_t out[4][4]) {
    if (br == BLEND_NONE) return;

    bool do_line_blend;
    if (br >= BLEND_DOMINANT) {
        do_line_blend = true;
    } else if (tr != BLEND_NONE && !color_eq(e, g)) {
        /* Preserve sharp 90-degree corners & thin 1-pixel strokes */
        do_line_blend = false;
    } else if (bl != BLEND_NONE && !color_eq(e, c)) {
        do_line_blend = false;
    } else if (color_eq(g, h) && color_eq(h, i) && color_eq(i, f) && color_eq(f, c) && !color_eq(e, i)) {
        /* Avoid rounding inside uniform L-corners */
        do_line_blend = false;
    } else {
        do_line_blend = true;
    }

    uint32_t px = (color_dist(e, f) <= color_dist(e, h)) ? f : h;

    if (do_line_blend) {
        float fg = color_dist(f, g);
        float hc = color_dist(h, c);

        bool have_shallow = (XBRZ_STEEP_RATIO * fg <= hc) && (e != g) && (d != g);
        bool have_steep   = (XBRZ_STEEP_RATIO * hc <= fg) && (e != c) && (b != c);

        if (have_shallow) {
            if (have_steep) {
                /* Combined shallow + steep tight curve */
                blend4(out, rot, 3, 1, px, 3, 4);
                blend4(out, rot, 1, 3, px, 3, 4);
                blend4(out, rot, 3, 0, px, 1, 4);
                blend4(out, rot, 0, 3, px, 1, 4);
                blend4(out, rot, 2, 2, px, 1, 3);
                set4(out, rot, 3, 2, px);
                set4(out, rot, 2, 3, px);
                set4(out, rot, 3, 3, px);
            } else {
                /* Shallow 2:1 slope: y = 4 - x/2 */
                blend4(out, rot, 3, 0, px, 1, 4);
                blend4(out, rot, 3, 1, px, 3, 4);
                blend4(out, rot, 2, 2, px, 1, 4);
                blend4(out, rot, 2, 3, px, 3, 4);
                set4(out, rot, 3, 2, px);
                set4(out, rot, 3, 3, px);
            }
        } else if (have_steep) {
            /* Steep 1:2 slope: x = 4 - y/2 */
            blend4(out, rot, 0, 3, px, 1, 4);
            blend4(out, rot, 1, 3, px, 3, 4);
            blend4(out, rot, 2, 2, px, 1, 4);
            blend4(out, rot, 3, 2, px, 3, 4);
            set4(out, rot, 2, 3, px);
            set4(out, rot, 3, 3, px);
        } else {
            /* 45-degree diagonal: x + y = 6 */
            blend4(out, rot, 3, 2, px, 1, 2);
            blend4(out, rot, 2, 3, px, 1, 2);
            set4(out, rot, 3, 3, px);
        }
    } else {
        /* Sharp corner: gentle 21% corner-tip anti-aliasing */
        blend4(out, rot, 3, 3, px, 21, 100);
    }
}

static uint32_t *xbrz_scale_4x(const uint32_t *src, int w, int h, bool has_mask, const uint8_t *blend) {
    int dw = w * 4;
    int dh = h * 4;
    uint32_t *dst = (uint32_t *)malloc((size_t)dw * (size_t)dh * sizeof(uint32_t));
    if (!dst) return NULL;

    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint32_t pe = src[y * w + x];
            uint8_t bm = blend[y * w + x];
            int oy = y * 4;
            int ox = x * 4;

            if (bm == 0) {
                for (int r = 0; r < 4; r++) {
                    uint32_t *row = &dst[(oy + r) * dw + ox];
                    row[0] = pe; row[1] = pe; row[2] = pe; row[3] = pe;
                }
                continue;
            }

            uint32_t pa = sample_src(src, w, h, x - 1, y - 1, has_mask);
            uint32_t pb = sample_src(src, w, h, x,     y - 1, has_mask);
            uint32_t pc = sample_src(src, w, h, x + 1, y - 1, has_mask);
            uint32_t pd = sample_src(src, w, h, x - 1, y,     has_mask);
            uint32_t pf = sample_src(src, w, h, x + 1, y,     has_mask);
            uint32_t pg = sample_src(src, w, h, x - 1, y + 1, has_mask);
            uint32_t ph = sample_src(src, w, h, x,     y + 1, has_mask);
            uint32_t pi = sample_src(src, w, h, x + 1, y + 1, has_mask);

            uint8_t tl = get_corner(bm, SHIFT_TL);
            uint8_t tr = get_corner(bm, SHIFT_TR);
            uint8_t br = get_corner(bm, SHIFT_BR);
            uint8_t bl = get_corner(bm, SHIFT_BL);

            uint32_t out[4][4];
            for (int r = 0; r < 4; r++) {
                out[r][0] = pe; out[r][1] = pe; out[r][2] = pe; out[r][3] = pe;
            }

            /* 0 deg (BR) */
            blend_corner_4x(pb, pc, pd, pe, pf, pg, ph, pi, tr, br, bl, 0, out);
            /* 90 deg CW (BL) */
            blend_corner_4x(pf, pi, pb, pe, ph, pa, pd, pg, br, bl, tl, 1, out);
            /* 180 deg (TL) */
            blend_corner_4x(ph, pg, pf, pe, pd, pc, pb, pa, bl, tl, tr, 2, out);
            /* 270 deg CW (TR) */
            blend_corner_4x(pd, pa, ph, pe, pb, pi, pf, pc, tl, tr, br, 3, out);

            for (int r = 0; r < 4; r++) {
                uint32_t *row = &dst[(oy + r) * dw + ox];
                row[0] = out[r][0];
                row[1] = out[r][1];
                row[2] = out[r][2];
                row[3] = out[r][3];
            }
        }
    }
    return dst;
}

/* =========================================================================
 * Stage 2b: Single-pass 2xBRZ Fallback (for very large > 256x256 textures)
 * ========================================================================= */
static inline void rot2_coords(int rot, int r, int c, int *oy, int *ox) {
    switch (rot) {
        case 0:  *oy = r;     *ox = c;     break;
        case 1:  *oy = c;     *ox = 1 - r; break;
        case 2:  *oy = 1 - r; *ox = 1 - c; break;
        default: *oy = 1 - c; *ox = r;     break;
    }
}

static inline void blend2(uint32_t out[2][2], int rot, int r, int c, uint32_t px, int num, int den) {
    int oy, ox;
    rot2_coords(rot, r, c, &oy, &ox);
    out[oy][ox] = blend_px(out[oy][ox], px, num, den);
}

static inline void blend_corner_2x(
        uint32_t b, uint32_t c, uint32_t d, uint32_t e, uint32_t f,
        uint32_t g, uint32_t h, uint32_t i,
        uint8_t tr, uint8_t br, uint8_t bl,
        int rot, uint32_t out[2][2]) {
    if (br == BLEND_NONE) return;

    bool do_line_blend;
    if (br >= BLEND_DOMINANT) {
        do_line_blend = true;
    } else if (tr != BLEND_NONE && !color_eq(e, g)) {
        do_line_blend = false;
    } else if (bl != BLEND_NONE && !color_eq(e, c)) {
        do_line_blend = false;
    } else if (color_eq(g, h) && color_eq(h, i) && color_eq(i, f) && color_eq(f, c) && !color_eq(e, i)) {
        do_line_blend = false;
    } else {
        do_line_blend = true;
    }

    uint32_t px = (color_dist(e, f) <= color_dist(e, h)) ? f : h;

    if (do_line_blend) {
        float fg = color_dist(f, g);
        float hc = color_dist(h, c);

        bool have_shallow = (XBRZ_STEEP_RATIO * fg <= hc) && (e != g) && (d != g);
        bool have_steep   = (XBRZ_STEEP_RATIO * hc <= fg) && (e != c) && (b != c);

        if (have_shallow) {
            if (have_steep) {
                blend2(out, rot, 1, 0, px, 1, 4);
                blend2(out, rot, 0, 1, px, 1, 4);
                blend2(out, rot, 1, 1, px, 5, 6);
            } else {
                blend2(out, rot, 1, 0, px, 1, 4);
                blend2(out, rot, 1, 1, px, 3, 4);
            }
        } else if (have_steep) {
            blend2(out, rot, 0, 1, px, 1, 4);
            blend2(out, rot, 1, 1, px, 3, 4);
        } else {
            blend2(out, rot, 1, 1, px, 1, 2);
        }
    } else {
        blend2(out, rot, 1, 1, px, 21, 100);
    }
}

static uint32_t *xbrz_scale_2x(const uint32_t *src, int w, int h, bool has_mask, const uint8_t *blend) {
    int dw = w * 2;
    int dh = h * 2;
    uint32_t *dst = (uint32_t *)malloc((size_t)dw * (size_t)dh * sizeof(uint32_t));
    if (!dst) return NULL;

    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint32_t pe = src[y * w + x];
            uint8_t bm = blend[y * w + x];
            int oy = y * 2;
            int ox = x * 2;

            if (bm == 0) {
                dst[(oy + 0) * dw + (ox + 0)] = pe;
                dst[(oy + 0) * dw + (ox + 1)] = pe;
                dst[(oy + 1) * dw + (ox + 0)] = pe;
                dst[(oy + 1) * dw + (ox + 1)] = pe;
                continue;
            }

            uint32_t pa = sample_src(src, w, h, x - 1, y - 1, has_mask);
            uint32_t pb = sample_src(src, w, h, x,     y - 1, has_mask);
            uint32_t pc = sample_src(src, w, h, x + 1, y - 1, has_mask);
            uint32_t pd = sample_src(src, w, h, x - 1, y,     has_mask);
            uint32_t pf = sample_src(src, w, h, x + 1, y,     has_mask);
            uint32_t pg = sample_src(src, w, h, x - 1, y + 1, has_mask);
            uint32_t ph = sample_src(src, w, h, x,     y + 1, has_mask);
            uint32_t pi = sample_src(src, w, h, x + 1, y + 1, has_mask);

            uint8_t tl = get_corner(bm, SHIFT_TL);
            uint8_t tr = get_corner(bm, SHIFT_TR);
            uint8_t br = get_corner(bm, SHIFT_BR);
            uint8_t bl = get_corner(bm, SHIFT_BL);

            uint32_t out[2][2] = { { pe, pe }, { pe, pe } };
            blend_corner_2x(pb, pc, pd, pe, pf, pg, ph, pi, tr, br, bl, 0, out);
            blend_corner_2x(pf, pi, pb, pe, ph, pa, pd, pg, br, bl, tl, 1, out);
            blend_corner_2x(ph, pg, pf, pe, pd, pc, pb, pa, bl, tl, tr, 2, out);
            blend_corner_2x(pd, pa, ph, pe, pb, pi, pf, pc, tl, tr, br, 3, out);

            dst[(oy + 0) * dw + (ox + 0)] = out[0][0];
            dst[(oy + 0) * dw + (ox + 1)] = out[0][1];
            dst[(oy + 1) * dw + (ox + 0)] = out[1][0];
            dst[(oy + 1) * dw + (ox + 1)] = out[1][1];
        }
    }
    return dst;
}

/* =========================================================================
 * Stage 2c: Exact Analytical 6xBRZ Subpixel Synthesis
 * ========================================================================= */
static inline void rot6_coords(int rot, int r, int c, int *oy, int *ox) {
    switch (rot) {
        case 0:  *oy = r;     *ox = c;     break; /* 0 deg:   active = BR */
        case 1:  *oy = c;     *ox = 5 - r; break; /* 90 CW:   active = BL */
        case 2:  *oy = 5 - r; *ox = 5 - c; break; /* 180 deg: active = TL */
        default: *oy = 5 - c; *ox = r;     break; /* 270 CW:  active = TR */
    }
}

static inline void blend6(uint32_t out[6][6], int rot, int r, int c, uint32_t px, int num, int den) {
    int oy, ox;
    rot6_coords(rot, r, c, &oy, &ox);
    out[oy][ox] = blend_px(out[oy][ox], px, num, den);
}

static inline void set6(uint32_t out[6][6], int rot, int r, int c, uint32_t px) {
    int oy, ox;
    rot6_coords(rot, r, c, &oy, &ox);
    out[oy][ox] = px;
}

static inline void blend_corner_6x(
        uint32_t b, uint32_t c, uint32_t d, uint32_t e, uint32_t f,
        uint32_t g, uint32_t h, uint32_t i,
        uint8_t tr, uint8_t br, uint8_t bl,
        int rot, uint32_t out[6][6]) {
    if (br == BLEND_NONE) return;

    bool do_line_blend;
    if (br >= BLEND_DOMINANT) {
        do_line_blend = true;
    } else if (tr != BLEND_NONE && !color_eq(e, g)) {
        do_line_blend = false;
    } else if (bl != BLEND_NONE && !color_eq(e, c)) {
        do_line_blend = false;
    } else if (color_eq(g, h) && color_eq(h, i) && color_eq(i, f) && color_eq(f, c) && !color_eq(e, i)) {
        do_line_blend = false;
    } else {
        do_line_blend = true;
    }

    uint32_t px = (color_dist(e, f) <= color_dist(e, h)) ? f : h;

    if (do_line_blend) {
        float fg = color_dist(f, g);
        float hc = color_dist(h, c);

        bool have_shallow = (XBRZ_STEEP_RATIO * fg <= hc) && (e != g) && (d != g);
        bool have_steep   = (XBRZ_STEEP_RATIO * hc <= fg) && (e != c) && (b != c);

        if (have_shallow) {
            if (have_steep) {
                /* Combined shallow + steep: union of y = 6 - x/2 and x = 6 - y/2 */
                blend6(out, rot, 5, 0, px, 1, 4);
                blend6(out, rot, 5, 1, px, 3, 4);
                blend6(out, rot, 4, 2, px, 1, 4);
                blend6(out, rot, 4, 3, px, 3, 4);
                blend6(out, rot, 0, 5, px, 1, 4);
                blend6(out, rot, 1, 5, px, 3, 4);
                blend6(out, rot, 2, 4, px, 1, 4);
                blend6(out, rot, 3, 4, px, 3, 4);
                set6(out, rot, 5, 2, px); set6(out, rot, 5, 3, px);
                set6(out, rot, 5, 4, px); set6(out, rot, 5, 5, px);
                set6(out, rot, 4, 4, px); set6(out, rot, 4, 5, px);
                set6(out, rot, 3, 5, px); set6(out, rot, 2, 5, px);
            } else {
                /* Shallow 2:1 slope: y = 6 - x/2 */
                blend6(out, rot, 5, 0, px, 1, 4);
                blend6(out, rot, 5, 1, px, 3, 4);
                blend6(out, rot, 4, 2, px, 1, 4);
                blend6(out, rot, 4, 3, px, 3, 4);
                blend6(out, rot, 3, 4, px, 1, 4);
                blend6(out, rot, 3, 5, px, 3, 4);
                set6(out, rot, 5, 2, px); set6(out, rot, 5, 3, px);
                set6(out, rot, 5, 4, px); set6(out, rot, 5, 5, px);
                set6(out, rot, 4, 4, px); set6(out, rot, 4, 5, px);
            }
        } else if (have_steep) {
            /* Steep 1:2 slope: x = 6 - y/2 */
            blend6(out, rot, 0, 5, px, 1, 4);
            blend6(out, rot, 1, 5, px, 3, 4);
            blend6(out, rot, 2, 4, px, 1, 4);
            blend6(out, rot, 3, 4, px, 3, 4);
            blend6(out, rot, 4, 3, px, 1, 4);
            blend6(out, rot, 5, 3, px, 3, 4);
            set6(out, rot, 2, 5, px); set6(out, rot, 3, 5, px);
            set6(out, rot, 4, 5, px); set6(out, rot, 5, 5, px);
            set6(out, rot, 4, 4, px); set6(out, rot, 5, 4, px);
        } else {
            /* 45-degree diagonal: x + y = 9 */
            blend6(out, rot, 5, 3, px, 1, 2);
            blend6(out, rot, 4, 4, px, 1, 2);
            blend6(out, rot, 3, 5, px, 1, 2);
            set6(out, rot, 5, 4, px);
            set6(out, rot, 4, 5, px);
            set6(out, rot, 5, 5, px);
        }
    } else {
        /* Sharp corner: proportional tip AA matching 4xBRZ radius */
        blend6(out, rot, 5, 5, px, 45, 100);
    }
}

static uint32_t *xbrz_scale_6x(const uint32_t *src, int w, int h, bool has_mask, const uint8_t *blend) {
    int dw = w * 6;
    int dh = h * 6;
    uint32_t *dst = (uint32_t *)malloc((size_t)dw * (size_t)dh * sizeof(uint32_t));
    if (!dst) return NULL;

    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint32_t pe = src[y * w + x];
            uint8_t bm = blend[y * w + x];
            int oy = y * 6;
            int ox = x * 6;

            if (bm == 0) {
                for (int r = 0; r < 6; r++) {
                    uint32_t *row = &dst[(oy + r) * dw + ox];
                    row[0] = pe; row[1] = pe; row[2] = pe;
                    row[3] = pe; row[4] = pe; row[5] = pe;
                }
                continue;
            }

            uint32_t pa = sample_src(src, w, h, x - 1, y - 1, has_mask);
            uint32_t pb = sample_src(src, w, h, x,     y - 1, has_mask);
            uint32_t pc = sample_src(src, w, h, x + 1, y - 1, has_mask);
            uint32_t pd = sample_src(src, w, h, x - 1, y,     has_mask);
            uint32_t pf = sample_src(src, w, h, x + 1, y,     has_mask);
            uint32_t pg = sample_src(src, w, h, x - 1, y + 1, has_mask);
            uint32_t ph = sample_src(src, w, h, x,     y + 1, has_mask);
            uint32_t pi = sample_src(src, w, h, x + 1, y + 1, has_mask);

            uint8_t tl = get_corner(bm, SHIFT_TL);
            uint8_t tr = get_corner(bm, SHIFT_TR);
            uint8_t br = get_corner(bm, SHIFT_BR);
            uint8_t bl = get_corner(bm, SHIFT_BL);

            uint32_t out[6][6];
            for (int r = 0; r < 6; r++) {
                out[r][0] = pe; out[r][1] = pe; out[r][2] = pe;
                out[r][3] = pe; out[r][4] = pe; out[r][5] = pe;
            }

            blend_corner_6x(pb, pc, pd, pe, pf, pg, ph, pi, tr, br, bl, 0, out);
            blend_corner_6x(pf, pi, pb, pe, ph, pa, pd, pg, br, bl, tl, 1, out);
            blend_corner_6x(ph, pg, pf, pe, pd, pc, pb, pa, bl, tl, tr, 2, out);
            blend_corner_6x(pd, pa, ph, pe, pb, pi, pf, pc, tl, tr, br, 3, out);

            for (int r = 0; r < 6; r++) {
                uint32_t *row = &dst[(oy + r) * dw + ox];
                memcpy(row, out[r], 6u * sizeof(uint32_t));
            }
        }
    }
    return dst;
}

uint32_t *xbrz_upscale_rgba_factor(const uint32_t *src, int w, int h, bool has_mask,
                                   int factor, int *out_w, int *out_h) {
    if (!src || w <= 0 || h <= 0) return NULL;

    size_t n = (size_t)w * (size_t)h;
    uint8_t *blend = (uint8_t *)calloc(n, 1u);
    if (!blend) return NULL;

    compute_corner_blends(src, w, h, has_mask, blend);

    uint32_t *res;
    if (n > 65536u || factor <= 2) {
        res = xbrz_scale_2x(src, w, h, has_mask, blend);
        if (res) {
            if (out_w) *out_w = w * 2;
            if (out_h) *out_h = h * 2;
        }
    } else if (factor >= 6) {
        res = xbrz_scale_6x(src, w, h, has_mask, blend);
        if (res) {
            if (out_w) *out_w = w * 6;
            if (out_h) *out_h = h * 6;
        }
    } else {
        res = xbrz_scale_4x(src, w, h, has_mask, blend);
        if (res) {
            if (out_w) *out_w = w * 4;
            if (out_h) *out_h = h * 4;
        }
    }

    free(blend);
    return res;
}

uint32_t *xbrz_upscale_rgba(const uint32_t *src, int w, int h, bool has_mask,
                            int *out_w, int *out_h) {
    return xbrz_upscale_rgba_factor(src, w, h, has_mask, 4, out_w, out_h);
}

/* =========================================================================
 * Style-Preserving MMPX 2x Pixel-Art Upscaler (McGuire & Mara)
 * ========================================================================= */
static inline uint32_t mmpx_luma(uint32_t c) {
    /* Transparent texels rank brightest so dark opaque outlines always win */
    if (px_a(c) == 0) return 1024u;
    return (uint32_t)(px_r(c) + px_g(c) + px_b(c) + 1);
}

static inline bool any_eq3(uint32_t b, uint32_t a0, uint32_t a1, uint32_t a2) {
    return b == a0 || b == a1 || b == a2;
}

static inline bool all_eq2(uint32_t b, uint32_t a0, uint32_t a1) {
    return b == a0 && b == a1;
}

static inline bool all_eq3(uint32_t b, uint32_t a0, uint32_t a1, uint32_t a2) {
    return b == a0 && b == a1 && b == a2;
}

static inline bool all_eq4(uint32_t b, uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    return b == a0 && b == a1 && b == a2 && b == a3;
}

static inline bool none_eq2(uint32_t b, uint32_t a0, uint32_t a1) {
    return b != a0 && b != a1;
}

static inline bool none_eq4(uint32_t b, uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    return b != a0 && b != a1 && b != a2 && b != a3;
}

uint32_t *mmpx_upscale_rgba(const uint32_t *src, int w, int h, bool has_mask,
                            int *out_w, int *out_h) {
    if (!src || w <= 0 || h <= 0) return NULL;
    int dw = w * 2;
    int dh = h * 2;
    uint32_t *dst = (uint32_t *)malloc((size_t)dw * (size_t)dh * sizeof(uint32_t));
    if (!dst) return NULL;

    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint32_t E = src[y * w + x];
            uint32_t A = sample_src(src, w, h, x - 1, y - 1, has_mask);
            uint32_t B = sample_src(src, w, h, x,     y - 1, has_mask);
            uint32_t C = sample_src(src, w, h, x + 1, y - 1, has_mask);
            uint32_t D = sample_src(src, w, h, x - 1, y,     has_mask);
            uint32_t F = sample_src(src, w, h, x + 1, y,     has_mask);
            uint32_t G = sample_src(src, w, h, x - 1, y + 1, has_mask);
            uint32_t H = sample_src(src, w, h, x,     y + 1, has_mask);
            uint32_t I = sample_src(src, w, h, x + 1, y + 1, has_mask);

            uint32_t J = E, K = E, L = E, M = E;

            if ((A ^ E) | (B ^ E) | (C ^ E) | (D ^ E) | (F ^ E) | (G ^ E) | (H ^ E) | (I ^ E)) {
                uint32_t P = sample_src(src, w, h, x,     y - 2, has_mask);
                uint32_t S = sample_src(src, w, h, x,     y + 2, has_mask);
                uint32_t Q = sample_src(src, w, h, x - 2, y,     has_mask);
                uint32_t R = sample_src(src, w, h, x + 2, y,     has_mask);

                uint32_t Bl = mmpx_luma(B);
                uint32_t Dl = mmpx_luma(D);
                uint32_t El = mmpx_luma(E);
                uint32_t Fl = mmpx_luma(F);
                uint32_t Hl = mmpx_luma(H);

                /* 1:1 slope corner rules (dark outlines dominate; preserve 90-deg corners & 1px islands) */
                if ((D == B && D != H && D != F) && (El >= Dl || E == A) && any_eq3(E, A, C, G) && ((El < Dl) || A != D || E != P || E != Q)) J = D;
                if ((B == F && B != D && B != H) && (El >= Bl || E == C) && any_eq3(E, A, C, I) && ((El < Bl) || C != B || E != P || E != R)) K = B;
                if ((H == D && H != F && H != B) && (El >= Hl || E == G) && any_eq3(E, A, G, I) && ((El < Hl) || G != H || E != S || E != Q)) L = H;
                if ((F == H && F != B && F != D) && (El >= Fl || E == I) && any_eq3(E, C, G, I) && ((El < Fl) || I != H || E != R || E != S)) M = F;

                /* Intersection & thin-bridge preservation */
                if ((E != F && all_eq4(E, C, I, D, Q) && all_eq2(F, B, H)) && (F != sample_src(src, w, h, x + 3, y, has_mask))) K = M = F;
                if ((E != D && all_eq4(E, A, G, F, R) && all_eq2(D, B, H)) && (D != sample_src(src, w, h, x - 3, y, has_mask))) J = L = D;
                if ((E != H && all_eq4(E, G, I, B, P) && all_eq2(H, D, F)) && (H != sample_src(src, w, h, x, y + 3, has_mask))) L = M = H;
                if ((E != B && all_eq4(E, A, C, H, S) && all_eq2(B, D, F)) && (B != sample_src(src, w, h, x, y - 3, has_mask))) J = K = B;

                /* 2:1 shallow & 1:2 steep slope rules */
                if (Bl < El && all_eq4(E, G, H, I, S) && none_eq4(E, A, D, C, F)) J = K = B;
                if (Hl < El && all_eq4(E, A, B, C, P) && none_eq4(E, D, G, I, F)) L = M = H;
                if (Fl < El && all_eq4(E, A, D, G, Q) && none_eq4(E, B, C, I, H)) K = M = F;
                if (Dl < El && all_eq4(E, C, F, I, R) && none_eq4(E, B, A, G, H)) J = L = D;

                if (H != B) {
                    if (H != A && H != E && H != C) {
                        if (all_eq3(H, G, F, R) && none_eq2(H, D, sample_src(src, w, h, x + 2, y - 1, has_mask))) L = M;
                        if (all_eq3(H, I, D, Q) && none_eq2(H, F, sample_src(src, w, h, x - 2, y - 1, has_mask))) M = L;
                    }
                    if (B != I && B != G && B != E) {
                        if (all_eq3(B, A, F, R) && none_eq2(B, D, sample_src(src, w, h, x + 2, y + 1, has_mask))) J = K;
                        if (all_eq3(B, C, D, Q) && none_eq2(B, F, sample_src(src, w, h, x - 2, y + 1, has_mask))) K = J;
                    }
                }
                if (F != D) {
                    if (D != I && D != E && D != C) {
                        if (all_eq3(D, A, H, S) && none_eq2(D, B, sample_src(src, w, h, x + 1, y + 2, has_mask))) J = L;
                        if (all_eq3(D, G, B, P) && none_eq2(D, H, sample_src(src, w, h, x + 1, y - 2, has_mask))) L = J;
                    }
                    if (F != E && F != A && F != G) {
                        if (all_eq3(F, C, H, S) && none_eq2(F, B, sample_src(src, w, h, x - 1, y + 2, has_mask))) K = M;
                        if (all_eq3(F, I, B, P) && none_eq2(F, H, sample_src(src, w, h, x - 1, y - 2, has_mask))) M = K;
                    }
                }
            }

            int oy = y * 2;
            int ox = x * 2;
            dst[(oy + 0) * dw + (ox + 0)] = J;
            dst[(oy + 0) * dw + (ox + 1)] = K;
            dst[(oy + 1) * dw + (ox + 0)] = L;
            dst[(oy + 1) * dw + (ox + 1)] = M;
        }
    }

    if (out_w) *out_w = dw;
    if (out_h) *out_h = dh;
    return dst;
}
