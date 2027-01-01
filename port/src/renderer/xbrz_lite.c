#include "xbrz_lite.h"

#include <stdlib.h>
#include <string.h>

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

static inline int iabs_x(int v) { return v < 0 ? -v : v; }

/* Perceptual YCbCr + Alpha color distance (standard xBRZ weights: 48*dY + 7*dCb + 6*dCr + alpha) */
static inline int color_dist(uint32_t c1, uint32_t c2) {
    if (c1 == c2) return 0;
    int a1 = px_a(c1), a2 = px_a(c2);
    int da = iabs_x(a1 - a2);
    if (a1 == 0 && a2 == 0) return 0;

    int dr = px_r(c1) - px_r(c2);
    int dg = px_g(c1) - px_g(c2);
    int db = px_b(c1) - px_b(c2);

    int dy  = iabs_x(( 77 * dr + 150 * dg +  29 * db) >> 8);
    int dcb = iabs_x((-43 * dr -  85 * dg + 128 * db) >> 8);
    int dcr = iabs_x((128 * dr - 107 * dg -  21 * db) >> 8);

    int rgb_d = 48 * dy + 7 * dcb + 6 * dcr;
    int min_a = (a1 < a2) ? a1 : a2;
    return ((rgb_d * min_a) >> 8) + 140 * da;
}

/* Threshold for considering two texels part of the same color region (~30 in RGB space) */
#define XBR_EQ_THRESH 1850

static inline bool color_eq(uint32_t c1, uint32_t c2) {
    return color_dist(c1, c2) < XBR_EQ_THRESH;
}

/* Alpha-weighted blend: dst * (den - num)/den + src * num/den */
static inline uint32_t blend_px(uint32_t dst, uint32_t src, int num, int den) {
    if (dst == src || num <= 0) return dst;
    if (num >= den) return src;
    int inv = den - num;
    int ad = px_a(dst);
    int as = px_a(src);
    int ao = (ad * inv + as * num + (den >> 1)) / den;
    if (ao <= 0) {
        int r = (px_r(dst) * inv + px_r(src) * num + (den >> 1)) / den;
        int g = (px_g(dst) * inv + px_g(src) * num + (den >> 1)) / den;
        int b = (px_b(dst) * inv + px_b(src) * num + (den >> 1)) / den;
        return pack_rgba(r, g, b, 0);
    }
    int wd = ad * inv;
    int ws = as * num;
    int wtot = wd + ws;
    if (wtot <= 0) return pack_rgba(0, 0, 0, 0);
    int r = (px_r(dst) * wd + px_r(src) * ws + (wtot >> 1)) / wtot;
    int g = (px_g(dst) * wd + px_g(src) * ws + (wtot >> 1)) / wtot;
    int b = (px_b(dst) * wd + px_b(src) * ws + (wtot >> 1)) / wtot;
    return pack_rgba(r, g, b, ao);
}

void xbrz_bleed_alpha(uint32_t *rgba, int w, int h) {
    if (!rgba || w <= 0 || h <= 0) return;
    size_t count = (size_t)w * (size_t)h;
    uint32_t *tmp = (uint32_t *)malloc(count * sizeof(uint32_t));
    if (!tmp) return;

    /* Two dilation passes ensure even diagonal bilinear taps never read black transparent RGB */
    for (int pass = 0; pass < 2; pass++) {
        memcpy(tmp, rgba, count * sizeof(uint32_t));
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                uint32_t cur = tmp[y * w + x];
                if (px_a(cur) > 0) continue;
                /* On pass 2, skip pixels already filled on pass 1 */
                if (pass == 1 && (cur & 0x00FFFFFFu) != 0) continue;
                int sr = 0, sg = 0, sb = 0, cnt = 0;
                for (int dy = -1; dy <= 1; dy++) {
                    int ny = y + dy;
                    if (ny < 0 || ny >= h) continue;
                    for (int dx = -1; dx <= 1; dx++) {
                        int nx = x + dx;
                        if (nx < 0 || nx >= w || (dx == 0 && dy == 0)) continue;
                        uint32_t nb = tmp[ny * w + nx];
                        if (px_a(nb) > 0 || (pass == 1 && (nb & 0x00FFFFFFu) != 0)) {
                            int wt = (dx == 0 || dy == 0) ? 2 : 1;
                            sr += px_r(nb) * wt;
                            sg += px_g(nb) * wt;
                            sb += px_b(nb) * wt;
                            cnt += wt;
                        }
                    }
                }
                if (cnt > 0) {
                    rgba[y * w + x] = pack_rgba(sr / cnt, sg / cnt, sb / cnt, 0);
                }
            }
        }
    }
    free(tmp);
}

static inline uint32_t sample_clamped(const uint32_t *src, int w, int h, int x, int y) {
    if (x < 0) x = 0; else if (x >= w) x = w - 1;
    if (y < 0) y = 0; else if (y >= h) y = h - 1;
    return src[y * w + x];
}

/*
 * Single corner evaluation of Hyllian/Zenju 2xBR edge-directed reconstruction.
 * Neighborhood rotated so we are evaluating the bottom-right subpixel (o_br)
 * along with its horizontal (o_bl) and vertical (o_tr) neighbors inside E:
 *
 *      .  b1 c1  .  .
 *      .   b  c c4  .
 *      d   e  f f4  .
 *      g   h  i i4  .
 *      .  h5 i5  .  .
 */
static inline void xbr2x_corner(
        uint32_t b, uint32_t c, uint32_t d, uint32_t e, uint32_t f,
        uint32_t g, uint32_t h, uint32_t i, uint32_t i4, uint32_t i5,
        uint32_t f4, uint32_t h5,
        uint32_t *o_br, uint32_t *o_bl, uint32_t *o_tr) {
    if (e == h || e == f) return;

    int wd1 = color_dist(e, c) + color_dist(e, g) + color_dist(i, h5) + color_dist(i, f4)
            + 4 * color_dist(h, f);
    int wd2 = color_dist(h, d) + color_dist(h, i5) + color_dist(f, i4) + color_dist(f, b)
            + 4 * color_dist(e, i);

    if (wd1 >= wd2) return;

    /* Pick whichever of f or h is closer to e for smooth anti-aliased edge color */
    uint32_t px = (color_dist(e, f) <= color_dist(e, h)) ? f : h;

    /* Preserve sharp intentional 90-degree corners & thin 1-pixel islands */
    bool has_support = (!color_eq(f, b) && !color_eq(f, c))
                    || (!color_eq(h, d) && !color_eq(h, g))
                    || (color_eq(e, i) && ((!color_eq(f, f4) && !color_eq(f, i4))
                                        || (!color_eq(h, h5) && !color_eq(h, i5))))
                    || color_eq(e, g)
                    || color_eq(e, c);

    if (!has_support) {
        *o_br = blend_px(*o_br, px, 1, 2);
        return;
    }

    int d_fg = color_dist(f, g);
    int d_hc = color_dist(h, c);

    /* Detect shallow (2:1) vs steep (1:2) vs 45-degree diagonal slopes */
    bool do_shallow = (d_fg * 2 <= d_hc) && !color_eq(e, g) && !color_eq(d, g);
    bool do_steep   = (d_hc * 2 <= d_fg) && !color_eq(e, c) && !color_eq(b, c);

    if (do_shallow && !do_steep) {
        *o_br = blend_px(*o_br, px, 3, 4);
        *o_bl = blend_px(*o_bl, px, 1, 4);
    } else if (do_steep && !do_shallow) {
        *o_br = blend_px(*o_br, px, 3, 4);
        *o_tr = blend_px(*o_tr, px, 1, 4);
    } else {
        *o_br = blend_px(*o_br, px, 5, 8);
        if (do_shallow) *o_bl = blend_px(*o_bl, px, 1, 6);
        if (do_steep)   *o_tr = blend_px(*o_tr, px, 1, 6);
    }
}

static uint32_t *xbr2x_pass(const uint32_t *src, int w, int h) {
    int dw = w * 2;
    int dh = h * 2;
    uint32_t *dst = (uint32_t *)malloc((size_t)dw * (size_t)dh * sizeof(uint32_t));
    if (!dst) return NULL;

    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint32_t a1 = sample_clamped(src, w, h, x - 1, y - 2);
            uint32_t b1 = sample_clamped(src, w, h, x,     y - 2);
            uint32_t c1 = sample_clamped(src, w, h, x + 1, y - 2);

            uint32_t a0 = sample_clamped(src, w, h, x - 2, y - 1);
            uint32_t pa = sample_clamped(src, w, h, x - 1, y - 1);
            uint32_t pb = sample_clamped(src, w, h, x,     y - 1);
            uint32_t pc = sample_clamped(src, w, h, x + 1, y - 1);
            uint32_t c4 = sample_clamped(src, w, h, x + 2, y - 1);

            uint32_t d0 = sample_clamped(src, w, h, x - 2, y);
            uint32_t pd = sample_clamped(src, w, h, x - 1, y);
            uint32_t pe = sample_clamped(src, w, h, x,     y);
            uint32_t pf = sample_clamped(src, w, h, x + 1, y);
            uint32_t f4 = sample_clamped(src, w, h, x + 2, y);

            uint32_t g0 = sample_clamped(src, w, h, x - 2, y + 1);
            uint32_t pg = sample_clamped(src, w, h, x - 1, y + 1);
            uint32_t ph = sample_clamped(src, w, h, x,     y + 1);
            uint32_t pi = sample_clamped(src, w, h, x + 1, y + 1);
            uint32_t i4 = sample_clamped(src, w, h, x + 2, y + 1);

            uint32_t g5 = sample_clamped(src, w, h, x - 1, y + 2);
            uint32_t h5 = sample_clamped(src, w, h, x,     y + 2);
            uint32_t i5 = sample_clamped(src, w, h, x + 1, y + 2);

            uint32_t e0 = pe, e1 = pe, e2 = pe, e3 = pe;

            /* Bottom-right corner (0 deg) */
            xbr2x_corner(pb, pc, pd, pe, pf, pg, ph, pi, i4, i5, f4, h5, &e3, &e2, &e1);
            /* Bottom-left corner (90 deg CW) */
            xbr2x_corner(pf, pi, pb, pe, ph, pa, pd, pg, g5, g0, h5, d0, &e2, &e0, &e3);
            /* Top-left corner (180 deg) */
            xbr2x_corner(ph, pg, pf, pe, pd, pc, pb, pa, a0, a1, d0, b1, &e0, &e1, &e2);
            /* Top-right corner (270 deg CW) */
            xbr2x_corner(pd, pa, ph, pe, pb, pi, pf, pc, c1, c4, b1, f4, &e1, &e3, &e0);

            int oy = y * 2;
            int ox = x * 2;
            dst[(oy + 0) * dw + (ox + 0)] = e0;
            dst[(oy + 0) * dw + (ox + 1)] = e1;
            dst[(oy + 1) * dw + (ox + 0)] = e2;
            dst[(oy + 1) * dw + (ox + 1)] = e3;
        }
    }
    return dst;
}

uint32_t *xbrz_upscale_rgba(const uint32_t *src, int w, int h, bool has_mask,
                            int *out_w, int *out_h) {
    if (!src || w <= 0 || h <= 0) return NULL;

    size_t n = (size_t)w * (size_t)h;
    uint32_t *prep = (uint32_t *)malloc(n * sizeof(uint32_t));
    if (!prep) return NULL;
    memcpy(prep, src, n * sizeof(uint32_t));
    if (has_mask) {
        xbrz_bleed_alpha(prep, w, h);
    }

    /* Pass 1: 1x -> 2x */
    uint32_t *s2 = xbr2x_pass(prep, w, h);
    free(prep);
    if (!s2) return NULL;

    int w2 = w * 2;
    int h2 = h * 2;

    /* For very large textures (> 256x256), stop at 2x to keep VRAM compact */
    if ((size_t)w * (size_t)h > 65536u) {
        if (has_mask) xbrz_bleed_alpha(s2, w2, h2);
        if (out_w) *out_w = w2;
        if (out_h) *out_h = h2;
        return s2;
    }

    /* Pass 2: 2x -> 4x */
    uint32_t *s4 = xbr2x_pass(s2, w2, h2);
    free(s2);
    if (!s4) return NULL;

    int w4 = w2 * 2;
    int h4 = h2 * 2;
    if (has_mask) xbrz_bleed_alpha(s4, w4, h4);
    if (out_w) *out_w = w4;
    if (out_h) *out_h = h4;
    return s4;
}
