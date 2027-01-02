#ifndef SNAKES_XBRZ_LITE_H
#define SNAKES_XBRZ_LITE_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Alpha-aware single-pass Zenju 4xBRZ pixel-art upscaler for Snakes HD 2D sprites.
 *
 * Synthesizes 4x4 geometric subpixel coverage directly from the original 1x sprite
 * grid with global 2x2 vertex corner consensus, perceptual BT.709 YCbCr+Alpha
 * distance, corner-preserving sharp-detail protection, and premultiplied-alpha
 * upload preparation for zero dark fringes under GPU bilinear filtering.
 */

/* Convert straight RGBA8888 to premultiplied RGBA8888 in-place (zeroes RGB when A==0). */
void xbrz_premultiply_rgba(uint32_t *rgba, int w, int h);

/* Upscale canonical straight RGBA8888 (GL_RGBA/GL_UNSIGNED_BYTE little-endian,
 * transparent texels == 0x00000000) by 4x (or 2x if > 256x256).
 * Caller must free() the returned buffer. Returns NULL on allocation failure. */
uint32_t *xbrz_upscale_rgba(const uint32_t *src, int w, int h, bool has_mask,
                            int *out_w, int *out_h);

#endif /* SNAKES_XBRZ_LITE_H */
