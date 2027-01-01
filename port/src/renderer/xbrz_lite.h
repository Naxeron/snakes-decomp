#ifndef SNAKES_XBRZ_LITE_H
#define SNAKES_XBRZ_LITE_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Alpha-aware 4xBRZ / edge-directed pixel-art upscaler for Snakes HD 2D sprites.
 *
 * Transforms low-res N-Gage / S60 HUD icons, score digits, arrows, gauges, and
 * menu logos into crisp, anti-aliased vector-like HD textures with zero dark alpha
 * fringes, executed once per sprite frame on texture cache upload.
 */

/* Bleed RGB from opaque neighbors into adjacent alpha=0 texels (eliminates dark bilinear fringes) */
void xbrz_bleed_alpha(uint32_t *rgba, int w, int h);

/* Upscale RGBA8888 (GL_RGBA/GL_UNSIGNED_BYTE little-endian) by 4x (or 2x if very large).
 * Caller must free() the returned buffer. Returns NULL on allocation failure. */
uint32_t *xbrz_upscale_rgba(const uint32_t *src, int w, int h, bool has_mask,
                            int *out_w, int *out_h);

#endif /* SNAKES_XBRZ_LITE_H */
