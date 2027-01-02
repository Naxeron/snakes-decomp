#include "gl_sprites.h"
#include "xbrz_lite.h"
#include "../runtime/mem.h"
#include "../runtime/hooks.h"

#include <stdlib.h>
#include <string.h>

/*
 * O(1) open-addressing sprite texture cache with 4xBRZ / Smooth / Pixel upscaling.
 * Uses a fast 8-tap fingerprint so dynamic in-place-mutated sprites (e.g. faded
 * life icons or composed splash bitmaps) automatically re-upload without hashing
 * the full pixel buffer linearly on every draw call.
 */
#define SPR_TABLE_CAP 1024u /* power of 2 */
#define SPR_TABLE_MSK (SPR_TABLE_CAP - 1u)

typedef struct SprEntry {
    uint32_t pix_addr;
    uint16_t w, h;
    uint8_t  has_mask;
    uint8_t  occupied;
    uint32_t fp;
    GLuint   tex;
} SprEntry;

static SprEntry s_table[SPR_TABLE_CAP];
static int      s_count = 0;
static int      s_mode  = -1;

static inline uint32_t sprite_fingerprint(const uint16_t *p, int count) {
    if (count <= 0) return 0u;
    uint32_t h = 2166136261u ^ (uint32_t)count;
    int last = count - 1;
    uint32_t taps[8] = {
        p[0],
        p[last >> 3],
        p[last >> 2],
        p[(last * 3) >> 3],
        p[last >> 1],
        p[(last * 5) >> 3],
        p[(last * 3) >> 2],
        p[last]
    };
    for (int i = 0; i < 8; i++) {
        h ^= taps[i];
        h *= 16777619u;
    }
    return h;
}

static inline uint32_t hash_key(uint32_t pix_addr, int w, int h, uint8_t has_mask) {
    uint32_t k = pix_addr ^ ((uint32_t)w * 0x9E3779B1u) ^ ((uint32_t)h * 0x85EBCA77u) ^ ((uint32_t)has_mask << 24);
    k ^= k >> 16;
    k *= 0x7FEB352Du;
    k ^= k >> 15;
    return k & SPR_TABLE_MSK;
}

void gl_sprites_init(void) {
    memset(s_table, 0, sizeof(s_table));
    s_count = 0;
    s_mode  = -1;
}

void gl_sprites_shutdown(bool delete_gl_objects) {
    if (delete_gl_objects) {
        for (uint32_t i = 0; i < SPR_TABLE_CAP; i++) {
            if (s_table[i].occupied && s_table[i].tex) {
                glDeleteTextures(1, &s_table[i].tex);
            }
        }
    }
    memset(s_table, 0, sizeof(s_table));
    s_count = 0;
    s_mode  = -1;
}

static void upload_sprite(GLuint tex, const uint16_t *src, int w, int h, uint8_t has_mask, int mode) {
    uint32_t *rgba = (uint32_t *)malloc((size_t)(w * h) * 4u);
    if (!rgba) return;

    int total = w * h;
    for (int i = 0; i < total; i++) {
        uint16_t v = src[i];
        if (has_mask && (v & 0xF000u) == 0) {
            rgba[i] = 0x00000000u;
        } else {
            uint32_t R = ((v >> 8) & 0xFu) * 17u;
            uint32_t G = ((v >> 4) & 0xFu) * 17u;
            uint32_t B = (v & 0xFu) * 17u;
            rgba[i] = 0xFF000000u | (B << 16) | (G << 8) | R;
        }
    }

    int up_w = w, up_h = h;
    uint32_t *upload = rgba;
    uint32_t *upscaled = NULL;
    GLint filt = GL_NEAREST;

    if (mode == SPRITE_MODE_4XBRZ || mode == SPRITE_MODE_6XBRZ) {
        int factor = (mode == SPRITE_MODE_6XBRZ) ? 6 : 4;
        upscaled = xbrz_upscale_rgba_factor(rgba, w, h, has_mask != 0, factor, &up_w, &up_h);
        if (upscaled) {
            if (has_mask) xbrz_premultiply_rgba(upscaled, up_w, up_h);
            upload = upscaled;
            filt = GL_LINEAR;
        } else {
            filt = GL_LINEAR;
        }
    } else if (mode == SPRITE_MODE_MMPX) {
        upscaled = mmpx_upscale_rgba(rgba, w, h, has_mask != 0, &up_w, &up_h);
        if (upscaled) {
            /* MMPX copies exact source pixels (a is 0 with rgb=0, or 255), already premultiplied. */
            upload = upscaled;
        }
        filt = GL_LINEAR;
    } else if (mode == SPRITE_MODE_SMOOTH || mode == SPRITE_MODE_BICUBIC) {
        /* Source rgba is already premultiplied; FS_TEX2D runs Sharp-Bilinear or Catmull-Rom. */
        filt = GL_LINEAR;
    } else if (mode == SPRITE_MODE_JINC) {
        /* FS_TEX2D samples premultiplied 1x texels via texelFetch (EWA Jinc2 + anti-ringing). */
        filt = GL_NEAREST;
    }

    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, up_w, up_h, 0, GL_RGBA, GL_UNSIGNED_BYTE, upload);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filt);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filt);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    free(upscaled);
    free(rgba);
}

GLuint gl_sprites_get_texture(uint32_t pix_addr, int w, int h, uint8_t has_mask) {
    if (!pix_addr || w <= 0 || h <= 0) return 0;

    int mode = g_cfg.hd_renderer ? g_cfg.hd_sprites : SPRITE_MODE_PIXEL;
    if (mode < 0) mode = 0;
    if (mode >= SPRITE_MODE_COUNT) mode = SPRITE_MODE_4XBRZ;

    if (s_mode != mode) {
        gl_sprites_shutdown(true);
        s_mode = mode;
    }

    /* Reset if table gets > 75% full to keep O(1) probe lengths tiny */
    if (s_count >= (int)(SPR_TABLE_CAP * 3u / 4u)) {
        gl_sprites_shutdown(true);
        s_mode = mode;
    }

    const uint16_t *src = (const uint16_t *)mem_ptr(pix_addr);
    uint32_t fp = sprite_fingerprint(src, w * h);
    uint32_t idx = hash_key(pix_addr, w, h, has_mask);

    for (uint32_t probe = 0; probe < SPR_TABLE_CAP; probe++) {
        SprEntry *e = &s_table[(idx + probe) & SPR_TABLE_MSK];
        if (!e->occupied) {
            glGenTextures(1, &e->tex);
            upload_sprite(e->tex, src, w, h, has_mask, mode);
            e->pix_addr = pix_addr;
            e->w        = (uint16_t)w;
            e->h        = (uint16_t)h;
            e->has_mask = has_mask;
            e->fp       = fp;
            e->occupied = 1;
            s_count++;
            return e->tex;
        }
        if (e->pix_addr == pix_addr && e->w == (uint16_t)w &&
            e->h == (uint16_t)h && e->has_mask == has_mask) {
            if (e->fp != fp) {
                upload_sprite(e->tex, src, w, h, has_mask, mode);
                e->fp = fp;
            }
            return e->tex;
        }
    }
    return 0;
}
