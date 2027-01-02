#ifndef SNAKES_XBRZ_LITE_H
#define SNAKES_XBRZ_LITE_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Alpha-aware CPU pixel-art upscalers for Snakes HD 2D sprites:
 *   - True single-pass Zenju 4xBRZ and 6xBRZ (with 2xBRZ fallback for >256x256)
 *   - Style-preserving MMPX 2x (McGuire & Mara)
 *   - Premultiplied-alpha texture upload helper for zero dark fringes
 */

/* Convert straight RGBA8888 to premultiplied RGBA8888 in-place (zeroes RGB when A==0). */
void xbrz_premultiply_rgba(uint32_t *rgba, int w, int h);

/* Upscale canonical straight RGBA8888 by factor 4 (4xBRZ) or 6 (6xBRZ), falling back
 * to 2xBRZ if w*h > 65536. Caller must free() the returned buffer. */
uint32_t *xbrz_upscale_rgba_factor(const uint32_t *src, int w, int h, bool has_mask,
                                   int factor, int *out_w, int *out_h);

/* Convenience wrapper for 4xBRZ. */
uint32_t *xbrz_upscale_rgba(const uint32_t *src, int w, int h, bool has_mask,
                            int *out_w, int *out_h);

/* Style-preserving MMPX 2x pixel-art upscaler (McGuire & Mara).
 * Caller must free() the returned buffer. */
uint32_t *mmpx_upscale_rgba(const uint32_t *src, int w, int h, bool has_mask,
                            int *out_w, int *out_h);

#endif /* SNAKES_XBRZ_LITE_H */
