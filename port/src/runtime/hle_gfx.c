#include "hle.h"
#include "symbian.h"
#include "font.h"

/* ================= CFbsBitmap Guest Object =================
   We store bitmap metadata inside the CFbsBitmap guest object itself (sizeof >= 24 bytes):
   +0: vptr
   +4: width
   +8: height
   +12: display_mode (EColor4K=10, EColor64K=7, etc.)
   +16: pixel_data_guest_addr (in guest RAM!)
   +20: stride_bytes */
static uint32_t s_bitmap_vtbl = 0;
static void thunk_bitmap_dtor(Cpu *cpu, void *ctx) {
    (void)ctx;
    uint32_t pix = mem_r32(cpu->r[0] + 16);
    if (pix) guest_free(pix);
    mem_w32(cpu->r[0] + 16, 0);
    if (cpu->r[1] & 1) guest_free(cpu->r[0]);
}

static uint32_t bitmap_bpp_bytes(int mode) {
    switch (mode) {
        case EColor4K:
        case EColor64K: return 2;
        case EColor16M: return 3;
        case ERgb:      return 4;
        case EGray256:
        case EColor256: return 1;
        default:        return 2;
    }
}

/* Convert a guest CFbsBitmap pixel buffer into g_rt.screen_rgba */
void rt_present_bitmap(uint32_t bmp) {
    if (g_rt.gl_frame_ready) return;
    if (!bmp) return;
    int w = (int)mem_r32(bmp + 4);
    int h = (int)mem_r32(bmp + 8);
    int mode = (int)mem_r32(bmp + 12);
    uint32_t pix = mem_r32(bmp + 16);
    int stride = (int)mem_r32(bmp + 20);
    if (!pix || w <= 0 || h <= 0) return;

    int cw = w < SCREEN_W ? w : SCREEN_W;
    int ch = h < SCREEN_H ? h : SCREEN_H;
    const uint8_t *base = mem_ptr(pix);

    for (int y = 0; y < ch; y++) {
        const uint8_t *row = base + y * stride;
        uint32_t *dst = g_rt.screen_rgba + y * SCREEN_W;
        if (mode == EColor4K) {
            /* Symbian EColor4K: 16-bit 0x0RGB (4 bits per channel) */
            const uint16_t *p16 = (const uint16_t *)row;
            for (int x = 0; x < cw; x++) {
                uint16_t v = p16[x];
                uint32_t R = ((v >> 8) & 0xFu) * 17u;
                uint32_t G = ((v >> 4) & 0xFu) * 17u;
                uint32_t B = (v & 0xFu) * 17u;
                dst[x] = 0xFF000000u | (R << 16) | (G << 8) | B;
            }
        } else if (mode == EColor64K) {
            /* RGB565 */
            const uint16_t *p16 = (const uint16_t *)row;
            for (int x = 0; x < cw; x++) {
                uint16_t v = p16[x];
                uint32_t R = ((v >> 11) & 0x1Fu) * 255u / 31u;
                uint32_t G = ((v >> 5) & 0x3Fu) * 255u / 63u;
                uint32_t B = (v & 0x1Fu) * 255u / 31u;
                dst[x] = 0xFF000000u | (R << 16) | (G << 8) | B;
            }
        } else {
            for (int x = 0; x < cw; x++) {
                uint32_t v = row[x];
                dst[x] = 0xFF000000u | (v << 16) | (v << 8) | v;
            }
        }
    }
    g_rt.frame_count++;
    g_rt.frame_dirty = true;
}

/* ================= CFbsBitGc & CFbsBitmapDevice & CFbsScreenDevice Vtables ================= */
/* CFbsBitGc guest object (64 bytes):
   +0:  vptr
   +4:  target_bitmap_addr (0 = direct screen)
   +8:  pen_color (Symbian TRgb: 0x00BBGGRR)
   +12: brush_color (Symbian TRgb: 0x00BBGGRR)
   +16: font_addr (CFont*)
   +20: clip_active (0/1)
   +24: clip_x1
   +28: clip_y1
   +32: clip_x2
   +36: clip_y2
   +40: origin_x
   +44: origin_y
   +48: pen_style (0=Null, 1=Solid)
   +52: brush_style (0=Null, 1=Solid)
   +56: draw_mode */
/* CFont guest object (32 bytes):
   +0:  vptr
   +4:  height_in_pixels
   +8:  ascent_in_pixels
   +12: style (0=LatinPlain12, 1=LatinBold12, 2=LatinBold19) */
static uint32_t s_gc_vtbl = 0;
static uint32_t s_dev_vtbl = 0;
static uint32_t s_font_vtbl = 0;
static uint32_t s_dsa_vtbl = 0;
static uint32_t s_keysnd_vtbl = 0;
static uint32_t s_keysnd_obj = 0;

/* CCoeStatic singleton registry (uid -> guest object ptr) */
#define MAX_COE_STATICS 16
static struct { uint32_t uid; uint32_t obj; } s_coe_statics[MAX_COE_STATICS];
static int s_num_coe_statics = 0;

static void thunk_noop(Cpu *cpu, void *ctx) { (void)cpu; (void)ctx; }
static void thunk_ret0(Cpu *cpu, void *ctx) { (void)ctx; cpu->r[0] = 0; }
static void thunk_dtor_generic(Cpu *cpu, void *ctx) {
    (void)ctx;
    if (cpu->r[1] & 1) guest_free(cpu->r[0]);
}

/* Plot a single pixel onto GC's target bitmap (or screen_rgba) respecting origin & clip rect.
   `trgb` is Symbian TRgb = 0x00BBGGRR. */
static inline void gc_put_pixel(uint32_t gc, int x, int y, uint32_t trgb) {
    x += (int32_t)mem_r32(gc + 40);
    y += (int32_t)mem_r32(gc + 44);
    if (mem_r32(gc + 20)) {
        if (x < (int32_t)mem_r32(gc + 24) || x >= (int32_t)mem_r32(gc + 32) ||
            y < (int32_t)mem_r32(gc + 28) || y >= (int32_t)mem_r32(gc + 36))
            return;
    }
    uint32_t R = trgb & 0xFFu;
    uint32_t G = (trgb >> 8) & 0xFFu;
    uint32_t B = (trgb >> 16) & 0xFFu;

    uint32_t dst_bmp = mem_r32(gc + 4);
    if (!dst_bmp) {
        if (x < 0 || x >= SCREEN_W || y < 0 || y >= SCREEN_H) return;
        g_rt.screen_rgba[y * SCREEN_W + x] = 0xFF000000u | (R << 16) | (G << 8) | B;
        g_rt.frame_dirty = true;
        return;
    }
    int dw = (int)mem_r32(dst_bmp + 4);
    int dh = (int)mem_r32(dst_bmp + 8);
    if (x < 0 || x >= dw || y < 0 || y >= dh) return;
    int mode = (int)mem_r32(dst_bmp + 12);
    uint32_t pix = mem_r32(dst_bmp + 16);
    int stride = (int)mem_r32(dst_bmp + 20);
    if (!pix) return;

    if (mode == EColor4K) {
        uint16_t c4k = (uint16_t)(((R >> 4) << 8) | ((G >> 4) << 4) | (B >> 4));
        mem_w16(pix + (uint32_t)(y * stride + x * 2), c4k);
    } else if (mode == EColor64K) {
        uint16_t c64k = (uint16_t)(((R >> 3) << 11) | ((G >> 2) << 5) | (B >> 3));
        mem_w16(pix + (uint32_t)(y * stride + x * 2), c64k);
    } else if (mode == ERgb) {
        mem_w32(pix + (uint32_t)(y * stride + x * 4), 0xFF000000u | (R << 16) | (G << 8) | B);
    } else {
        mem_w8(pix + (uint32_t)(y * stride + x), (uint8_t)((R + G + B) / 3u));
    }
}

/* Measure UTF-16LE descriptor text width in pixels for a given CFont* */
static int font_measure_des16(uint32_t font, uint32_t des) {
    int style = font ? (int)mem_r32(font + 12) : 0;
    uint32_t len = des_len(des);
    uint32_t data = des_data_addr(des);
    int w = 0;
    for (uint32_t i = 0; i < len; i++) {
        w += font_char_advance(mem_r16(data + i * 2), style);
    }
    return w;
}

/* Draw UTF-16LE text descriptor onto `gc` at baseline position `(bx, by)` */
static void gc_draw_text_at(uint32_t gc, uint32_t des, int bx, int by) {
    uint32_t font = mem_r32(gc + 16);
    int style = font ? (int)mem_r32(font + 12) : 0;
    uint32_t trgb = mem_r32(gc + 8);
    uint32_t len = des_len(des);
    uint32_t data = des_data_addr(des);
    if (!len) return;

    int cx = bx;
    /* Baseline alignment:
       - Style 0 (LatinPlain12, height=11): caps at [by-9 .. by-3], descenders at [by-2 .. by-1]
       - Style 1 (LatinBold12,  height=12): caps at [by-9 .. by-3], descenders at [by-2 .. by-1], 1px bold
       - Style 2 (LatinBold19,  height=18): 2x scale, caps at [by-16 .. by-3] */
    int top_y = (style == 2) ? (by - 16) : (by - 9);

    for (uint32_t i = 0; i < len; i++) {
        uint16_t ch = mem_r16(data + i * 2);
        if (ch == '\r' || ch == '\n' || ch == 0) continue;
        const BitmapGlyph *g = font_get_glyph(ch);
        if (style == 0) {
            for (int ry = 0; ry < 9; ry++) {
                uint8_t bits = g->rows[ry];
                if (!bits) continue;
                for (int rx = 0; rx < 7; rx++) {
                    if (bits & (0x80u >> rx)) gc_put_pixel(gc, cx + rx, top_y + ry, trgb);
                }
            }
        } else if (style == 1) {
            const BitmapGlyph *bo = font_get_bold_override(ch);
            if (bo) {
                for (int ry = 0; ry < 9; ry++) {
                    uint8_t bits = bo->rows[ry];
                    if (!bits) continue;
                    for (int rx = 0; rx < 8; rx++) {
                        if (bits & (0x80u >> rx)) gc_put_pixel(gc, cx + rx, top_y + ry, trgb);
                    }
                }
            } else {
                for (int ry = 0; ry < 9; ry++) {
                    uint8_t bits = g->rows[ry];
                    if (!bits) continue;
                    uint16_t bold = (uint16_t)bits | ((uint16_t)bits >> 1);
                    for (int rx = 0; rx < 8; rx++) {
                        if (bold & (0x80u >> rx)) gc_put_pixel(gc, cx + rx, top_y + ry, trgb);
                    }
                }
            }
        } else {
            /* Style 2: LatinBold19 (2x crisp scaled) */
            for (int ry = 0; ry < 9; ry++) {
                uint8_t bits = g->rows[ry];
                if (!bits) continue;
                for (int rx = 0; rx < 7; rx++) {
                    if (bits & (0x80u >> rx)) {
                        int px = cx + rx * 2;
                        int py = top_y + ry * 2;
                        gc_put_pixel(gc, px,     py,     trgb);
                        gc_put_pixel(gc, px + 1, py,     trgb);
                        gc_put_pixel(gc, px,     py + 1, trgb);
                        gc_put_pixel(gc, px + 1, py + 1, trgb);
                    }
                }
            }
        }
        cx += font_char_advance(ch, style);
    }
}

/* Bitmap-to-bitmap or bitmap-to-screen blit helper */
static void gc_do_bitblt(uint32_t gc, int dx, int dy, uint32_t src_bmp,
                         int sx0, int sy0, int sw, int sh,
                         uint32_t mask_bmp, int invert_mask) {
    if (!src_bmp) return;
    int bw = (int)mem_r32(src_bmp + 4), bh = (int)mem_r32(src_bmp + 8);
    if (sw < 0) { sx0 = 0; sy0 = 0; sw = bw; sh = bh; }
    if (sx0 < 0) { dx -= sx0; sw += sx0; sx0 = 0; }
    if (sy0 < 0) { dy -= sy0; sh += sy0; sy0 = 0; }
    if (sx0 + sw > bw) sw = bw - sx0;
    if (sy0 + sh > bh) sh = bh - sy0;
    if (sw <= 0 || sh <= 0) return;

    uint32_t dst_bmp = mem_r32(gc + 4);
    if (!dst_bmp && !mask_bmp && dx == 0 && dy == 0 && sx0 == 0 && sy0 == 0 && sw == bw && sh == bh) {
        rt_present_bitmap(src_bmp);
        return;
    }

    int smode = (int)mem_r32(src_bmp + 12);
    uint32_t spix = mem_r32(src_bmp + 16);
    int sstr = (int)mem_r32(src_bmp + 20);
    if (!spix) return;

    uint32_t mpix = mask_bmp ? mem_r32(mask_bmp + 16) : 0;
    int mstr = mask_bmp ? (int)mem_r32(mask_bmp + 20) : 0;
    int mmode = mask_bmp ? (int)mem_r32(mask_bmp + 12) : 0;
    int mw = mask_bmp ? (int)mem_r32(mask_bmp + 4) : 0;
    int mh = mask_bmp ? (int)mem_r32(mask_bmp + 8) : 0;

    if (!dst_bmp) {
        /* Direct blit into screen_rgba */
        for (int y = 0; y < sh; y++) {
            int ty = dy + y;
            if (ty < 0 || ty >= SCREEN_H) continue;
            for (int x = 0; x < sw; x++) {
                int tx = dx + x;
                if (tx < 0 || tx >= SCREEN_W) continue;
                if (mpix && (sx0 + x) < mw && (sy0 + y) < mh) {
                    uint32_t mv = (mmode == EColor4K || mmode == EColor64K)
                        ? mem_r16(mpix + (uint32_t)((sy0 + y) * mstr + (sx0 + x) * 2))
                        : mem_r8(mpix + (uint32_t)((sy0 + y) * mstr + (sx0 + x)));
                    bool opaque = invert_mask ? (mv != 0) : (mv == 0);
                    if (!opaque) continue;
                }
                uint32_t trgb = 0;
                if (smode == EColor4K) {
                    uint16_t v = mem_r16(spix + (uint32_t)((sy0 + y) * sstr + (sx0 + x) * 2));
                    uint32_t R = ((v >> 8) & 0xFu) * 17u, G = ((v >> 4) & 0xFu) * 17u, B = (v & 0xFu) * 17u;
                    trgb = R | (G << 8) | (B << 16);
                } else if (smode == EColor64K) {
                    uint16_t v = mem_r16(spix + (uint32_t)((sy0 + y) * sstr + (sx0 + x) * 2));
                    uint32_t R = ((v >> 11) & 0x1Fu) * 255u / 31u, G = ((v >> 5) & 0x3Fu) * 255u / 63u, B = (v & 0x1Fu) * 255u / 31u;
                    trgb = R | (G << 8) | (B << 16);
                } else {
                    uint32_t v = mem_r8(spix + (uint32_t)((sy0 + y) * sstr + (sx0 + x)));
                    trgb = v | (v << 8) | (v << 16);
                }
                gc_put_pixel(gc, tx, ty, trgb);
            }
        }
        g_rt.frame_count++;
        g_rt.frame_dirty = true;
        return;
    }

    int dw = (int)mem_r32(dst_bmp + 4), dh = (int)mem_r32(dst_bmp + 8);
    int dmode = (int)mem_r32(dst_bmp + 12);
    uint32_t dpix = mem_r32(dst_bmp + 16);
    int dstr = (int)mem_r32(dst_bmp + 20);
    if (!dpix) return;

    for (int y = 0; y < sh; y++) {
        int ty = dy + y;
        if (ty < 0 || ty >= dh) continue;
        for (int x = 0; x < sw; x++) {
            int tx = dx + x;
            if (tx < 0 || tx >= dw) continue;
            if (mpix && (sx0 + x) < mw && (sy0 + y) < mh) {
                uint32_t mv = (mmode == EColor4K || mmode == EColor64K)
                    ? mem_r16(mpix + (uint32_t)((sy0 + y) * mstr + (sx0 + x) * 2))
                    : mem_r8(mpix + (uint32_t)((sy0 + y) * mstr + (sx0 + x)));
                bool opaque = invert_mask ? (mv != 0) : (mv == 0);
                if (!opaque) continue;
            }
            if (smode == dmode && (smode == EColor4K || smode == EColor64K)) {
                mem_w16(dpix + (uint32_t)(ty * dstr + tx * 2),
                        mem_r16(spix + (uint32_t)((sy0 + y) * sstr + (sx0 + x) * 2)));
            } else {
                uint32_t trgb = 0;
                if (smode == EColor4K) {
                    uint16_t v = mem_r16(spix + (uint32_t)((sy0 + y) * sstr + (sx0 + x) * 2));
                    uint32_t R = ((v >> 8) & 0xFu) * 17u, G = ((v >> 4) & 0xFu) * 17u, B = (v & 0xFu) * 17u;
                    trgb = R | (G << 8) | (B << 16);
                } else if (smode == EColor64K) {
                    uint16_t v = mem_r16(spix + (uint32_t)((sy0 + y) * sstr + (sx0 + x) * 2));
                    uint32_t R = ((v >> 11) & 0x1Fu) * 255u / 31u, G = ((v >> 5) & 0x3Fu) * 255u / 63u, B = (v & 0x1Fu) * 255u / 31u;
                    trgb = R | (G << 8) | (B << 16);
                }
                gc_put_pixel(gc, tx, ty, trgb);
            }
        }
    }
}

static void thunk_gc_bitblt_pt(Cpu *cpu, void *ctx) {
    /* BitBlt(const TPoint& aPoint, const CFbsBitmap* aBitmap) */
    (void)ctx;
    uint32_t gc = cpu->r[0], pt = cpu->r[1], src_bmp = cpu->r[2];
    int dx = (int32_t)mem_r32(pt + 0), dy = (int32_t)mem_r32(pt + 4);
    gc_do_bitblt(gc, dx, dy, src_bmp, 0, 0, -1, -1, 0, 0);
}

static void thunk_gc_bitblt_rect(Cpu *cpu, void *ctx) {
    /* BitBlt(const TPoint& aPoint, const CFbsBitmap* aBitmap, const TRect& aRect) */
    (void)ctx;
    uint32_t gc = cpu->r[0], pt = cpu->r[1], src_bmp = cpu->r[2], rect = cpu->r[3];
    int dx = (int32_t)mem_r32(pt + 0), dy = (int32_t)mem_r32(pt + 4);
    int sx0 = (int32_t)mem_r32(rect + 0), sy0 = (int32_t)mem_r32(rect + 4);
    int sx1 = (int32_t)mem_r32(rect + 8), sy1 = (int32_t)mem_r32(rect + 12);
    gc_do_bitblt(gc, dx, dy, src_bmp, sx0, sy0, sx1 - sx0, sy1 - sy0, 0, 0);
}

static void thunk_gc_bitblt_masked(Cpu *cpu, void *ctx) {
    /* BitBltMasked(const TPoint&, const CFbsBitmap*, const TRect&, const CFbsBitmap* mask, TBool invert)
       Args: r0=this, r1=pt, r2=src_bmp, r3=rect, [sp+0]=mask_bmp, [sp+4]=invert_mask */
    (void)ctx;
    uint32_t gc = cpu->r[0], pt = cpu->r[1], src_bmp = cpu->r[2], rect = cpu->r[3];
    uint32_t mask_bmp = mem_r32(cpu->r[13] + 0);
    int invert = (int)mem_r32(cpu->r[13] + 4);
    int dx = (int32_t)mem_r32(pt + 0), dy = (int32_t)mem_r32(pt + 4);
    int sx0 = (int32_t)mem_r32(rect + 0), sy0 = (int32_t)mem_r32(rect + 4);
    int sx1 = (int32_t)mem_r32(rect + 8), sy1 = (int32_t)mem_r32(rect + 12);
    gc_do_bitblt(gc, dx, dy, src_bmp, sx0, sy0, sx1 - sx0, sy1 - sy0, mask_bmp, invert);
}

static void thunk_gc_clear(Cpu *cpu, void *ctx) {
    (void)ctx;
    uint32_t gc = cpu->r[0];
    uint32_t dst_bmp = mem_r32(gc + 4);
    uint32_t trgb = mem_r32(gc + 12); /* brush color */
    if (!dst_bmp) {
        uint32_t R = trgb & 0xFFu, G = (trgb >> 8) & 0xFFu, B = (trgb >> 16) & 0xFFu;
        uint32_t c = 0xFF000000u | (R << 16) | (G << 8) | B;
        for (int i = 0; i < SCREEN_W * SCREEN_H; i++) g_rt.screen_rgba[i] = c;
        g_rt.frame_dirty = true;
    } else {
        uint32_t pix = mem_r32(dst_bmp + 16);
        int h = (int)mem_r32(dst_bmp + 8), str = (int)mem_r32(dst_bmp + 20);
        if (pix && h > 0) memset(mem_ptr(pix), 0, (size_t)(h * str));
    }
}

static void thunk_gc_clear_rect(Cpu *cpu, void *ctx) {
    (void)ctx;
    uint32_t gc = cpu->r[0], rect = cpu->r[1];
    uint32_t trgb = mem_r32(gc + 12);
    int x0 = (int32_t)mem_r32(rect + 0), y0 = (int32_t)mem_r32(rect + 4);
    int x1 = (int32_t)mem_r32(rect + 8), y1 = (int32_t)mem_r32(rect + 12);
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++)
            gc_put_pixel(gc, x, y, trgb);
}

static void thunk_gc_set_origin(Cpu *cpu, void *ctx) {
    (void)ctx;
    mem_w32(cpu->r[0] + 40, mem_r32(cpu->r[1] + 0));
    mem_w32(cpu->r[0] + 44, mem_r32(cpu->r[1] + 4));
}
static void thunk_gc_set_draw_mode(Cpu *cpu, void *ctx) { (void)ctx; mem_w32(cpu->r[0] + 56, cpu->r[1]); }
static void thunk_gc_set_clip_rect(Cpu *cpu, void *ctx) {
    (void)ctx;
    uint32_t gc = cpu->r[0], rect = cpu->r[1];
    mem_w32(gc + 20, 1);
    mem_w32(gc + 24, mem_r32(rect + 0));
    mem_w32(gc + 28, mem_r32(rect + 4));
    mem_w32(gc + 32, mem_r32(rect + 8));
    mem_w32(gc + 36, mem_r32(rect + 12));
}
static void thunk_gc_cancel_clip_rect(Cpu *cpu, void *ctx) { (void)ctx; mem_w32(cpu->r[0] + 20, 0); }
static void thunk_gc_reset(Cpu *cpu, void *ctx) {
    (void)ctx;
    uint32_t gc = cpu->r[0];
    mem_w32(gc + 8, 0x00000000u);  /* black pen */
    mem_w32(gc + 12, 0x00FFFFFFu); /* white brush */
    mem_w32(gc + 16, 0);
    mem_w32(gc + 20, 0);
    mem_w32(gc + 40, 0);
    mem_w32(gc + 44, 0);
    mem_w32(gc + 48, 1);
    mem_w32(gc + 52, 0);
}
static void thunk_gc_use_font(Cpu *cpu, void *ctx)       { (void)ctx; mem_w32(cpu->r[0] + 16, cpu->r[1]); }
static void thunk_gc_discard_font(Cpu *cpu, void *ctx)   { (void)ctx; mem_w32(cpu->r[0] + 16, 0); }
static void thunk_gc_set_pen_color(Cpu *cpu, void *ctx)  { (void)ctx; mem_w32(cpu->r[0] + 8, mem_r32(cpu->r[1])); }
static void thunk_gc_set_pen_style(Cpu *cpu, void *ctx)  { (void)ctx; mem_w32(cpu->r[0] + 48, cpu->r[1]); }
static void thunk_gc_set_brush_color(Cpu *cpu, void *ctx){ (void)ctx; mem_w32(cpu->r[0] + 12, mem_r32(cpu->r[1])); }
static void thunk_gc_set_brush_style(Cpu *cpu, void *ctx){ (void)ctx; mem_w32(cpu->r[0] + 52, cpu->r[1]); }
static void thunk_gc_device(Cpu *cpu, void *ctx)         { (void)ctx; cpu->r[0] = g_rt.screen_dev_addr; }

static void thunk_gc_plot(Cpu *cpu, void *ctx) {
    (void)ctx;
    uint32_t gc = cpu->r[0], pt = cpu->r[1];
    gc_put_pixel(gc, (int32_t)mem_r32(pt + 0), (int32_t)mem_r32(pt + 4), mem_r32(gc + 8));
}

static void thunk_gc_draw_line(Cpu *cpu, void *ctx) {
    (void)ctx;
    uint32_t gc = cpu->r[0], p1 = cpu->r[1], p2 = cpu->r[2];
    int x0 = (int32_t)mem_r32(p1 + 0), y0 = (int32_t)mem_r32(p1 + 4);
    int x1 = (int32_t)mem_r32(p2 + 0), y1 = (int32_t)mem_r32(p2 + 4);
    uint32_t trgb = mem_r32(gc + 8);
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = -(y1 > y0 ? y1 - y0 : y0 - y1), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        gc_put_pixel(gc, x0, y0, trgb);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void thunk_gc_draw_rect(Cpu *cpu, void *ctx) {
    (void)ctx;
    uint32_t gc = cpu->r[0], rect = cpu->r[1];
    int x0 = (int32_t)mem_r32(rect + 0), y0 = (int32_t)mem_r32(rect + 4);
    int x1 = (int32_t)mem_r32(rect + 8), y1 = (int32_t)mem_r32(rect + 12);
    if (mem_r32(gc + 52) != 0) { /* brush fill */
        uint32_t bc = mem_r32(gc + 12);
        for (int y = y0; y < y1; y++)
            for (int x = x0; x < x1; x++)
                gc_put_pixel(gc, x, y, bc);
    }
    if (mem_r32(gc + 48) != 0 && x1 > x0 && y1 > y0) { /* pen outline */
        uint32_t pc = mem_r32(gc + 8);
        for (int x = x0; x < x1; x++) {
            gc_put_pixel(gc, x, y0, pc);
            gc_put_pixel(gc, x, y1 - 1, pc);
        }
        for (int y = y0; y < y1; y++) {
            gc_put_pixel(gc, x0, y, pc);
            gc_put_pixel(gc, x1 - 1, y, pc);
        }
    }
}

static void thunk_gc_draw_text_pt(Cpu *cpu, void *ctx) {
    /* DrawText(const TDesC& aText, const TPoint& aPosition) */
    (void)ctx;
    uint32_t gc = cpu->r[0], des = cpu->r[1], pt = cpu->r[2];
    int bx = (int32_t)mem_r32(pt + 0);
    int by = (int32_t)mem_r32(pt + 4);
    gc_draw_text_at(gc, des, bx, by);
}

static void thunk_gc_draw_text_box(Cpu *cpu, void *ctx) {
    /* DrawText(const TDesC& aText, const TRect& aBox, TInt aBaselineOffset, TTextAlign aAlignment, TInt aLeftMargin)
       Args: r0=this, r1=des, r2=box, r3=baseline_off, [sp+0]=align, [sp+4]=margin */
    (void)ctx;
    uint32_t gc = cpu->r[0], des = cpu->r[1], box = cpu->r[2];
    int base_off = (int32_t)cpu->r[3];
    int align = (int32_t)mem_r32(cpu->r[13] + 0);
    int margin = (int32_t)mem_r32(cpu->r[13] + 4);
    int x0 = (int32_t)mem_r32(box + 0), y0 = (int32_t)mem_r32(box + 4);
    int x1 = (int32_t)mem_r32(box + 8), y1 = (int32_t)mem_r32(box + 12);

    if (mem_r32(gc + 52) != 0) {
        uint32_t bc = mem_r32(gc + 12);
        for (int y = y0; y < y1; y++)
            for (int x = x0; x < x1; x++)
                gc_put_pixel(gc, x, y, bc);
    }

    int tw = font_measure_des16(mem_r32(gc + 16), des);
    int bx = x0 + margin;
    if (align == 1)      bx = x0 + ((x1 - x0) - tw) / 2; /* ECenter */
    else if (align == 2) bx = x1 - tw - margin;          /* ERight */

    uint32_t old_clip = mem_r32(gc + 20);
    uint32_t ox0 = mem_r32(gc + 24), oy0 = mem_r32(gc + 28), ox1 = mem_r32(gc + 32), oy1 = mem_r32(gc + 36);
    mem_w32(gc + 20, 1);
    mem_w32(gc + 24, (uint32_t)x0); mem_w32(gc + 28, (uint32_t)y0);
    mem_w32(gc + 32, (uint32_t)x1); mem_w32(gc + 36, (uint32_t)y1);
    gc_draw_text_at(gc, des, bx, y0 + base_off);
    mem_w32(gc + 20, old_clip);
    mem_w32(gc + 24, ox0); mem_w32(gc + 28, oy0); mem_w32(gc + 32, ox1); mem_w32(gc + 36, oy1);
}

static void thunk_dev_size_in_pixels(Cpu *cpu, void *ctx) {
    /* TSize SizeInPixels() const -> hidden ret in r0, this in r1 */
    (void)ctx;
    uint32_t ret = cpu->r[0];
    uint32_t dev = cpu->r[1];
    uint32_t bmp = mem_r32(dev + 4);
    mem_w32(ret + 0, bmp ? mem_r32(bmp + 4) : SCREEN_W);
    mem_w32(ret + 4, bmp ? mem_r32(bmp + 8) : SCREEN_H);
    cpu->r[0] = ret;
}
static void thunk_dev_display_mode(Cpu *cpu, void *ctx) {
    (void)ctx;
    uint32_t bmp = mem_r32(cpu->r[0] + 4);
    cpu->r[0] = bmp ? mem_r32(bmp + 12) : (uint32_t)g_rt.screen_display_mode;
}

/* ================= CFont Vtable Methods ================= */
static void thunk_font_height(Cpu *cpu, void *ctx)  { (void)ctx; cpu->r[0] = mem_r32(cpu->r[0] + 4); }
static void thunk_font_ascent(Cpu *cpu, void *ctx)  { (void)ctx; cpu->r[0] = mem_r32(cpu->r[0] + 8); }
static void thunk_font_descent(Cpu *cpu, void *ctx) {
    (void)ctx;
    uint32_t h = mem_r32(cpu->r[0] + 4), a = mem_r32(cpu->r[0] + 8);
    cpu->r[0] = (h > a) ? (h - a) : 2;
}
static void thunk_font_char_width(Cpu *cpu, void *ctx) {
    (void)ctx;
    int style = (int)mem_r32(cpu->r[0] + 12);
    cpu->r[0] = (uint32_t)font_char_advance((uint16_t)cpu->r[1], style);
}
static void thunk_font_text_width(Cpu *cpu, void *ctx) {
    (void)ctx;
    cpu->r[0] = (uint32_t)font_measure_des16(cpu->r[0], cpu->r[1]);
}
static void thunk_font_text_count(Cpu *cpu, void *ctx) {
    /* TextCount(const TDesC& aText, TInt aWidthInPixels [, TInt& aExcessWidthInPixels]) */
    (void)ctx;
    uint32_t font = cpu->r[0], des = cpu->r[1];
    int max_w = (int32_t)cpu->r[2];
    int style = (int)mem_r32(font + 12);
    uint32_t len = des_len(des), data = des_data_addr(des);
    int w = 0;
    uint32_t cnt = 0;
    while (cnt < len) {
        int adv = font_char_advance(mem_r16(data + cnt * 2), style);
        if (w + adv > max_w) break;
        w += adv;
        cnt++;
    }
    if (ctx != NULL && cpu->r[3]) {
        mem_w32(cpu->r[3], (uint32_t)(max_w - w));
    }
    cpu->r[0] = cnt;
}
static void thunk_font_max_char_width(Cpu *cpu, void *ctx) {
    (void)ctx;
    int style = (int)mem_r32(cpu->r[0] + 12);
    cpu->r[0] = (style == 2) ? 12u : (style == 1 ? 7u : 6u);
}

void hle_gfx_init(void) {
    s_keysnd_obj = 0;
    s_num_coe_statics = 0;
    memset(s_coe_statics, 0, sizeof(s_coe_statics));

    /* Build CFbsBitmap vtable */
    s_bitmap_vtbl = guest_static_alloc(32);
    mem_w32(s_bitmap_vtbl + 8, hle_register_thunk("CFbsBitmap::~", thunk_bitmap_dtor, NULL));

    /* Build CGraphicsContext / CBitmapContext / CFbsBitGc vtable (verified against gdi.h & 6r45_1.app!):
       +8:   dtor
       +12:  Device()
       +16:  SetOrigin(const TPoint&)
       +20:  SetDrawMode(TDrawMode)
       +24:  SetClippingRect(const TRect&)
       +28:  CancelClippingRect()
       +32:  Reset()
       +36:  UseFont(const CFont*)
       +40:  DiscardFont()
       +44:  SetUnderlineStyle
       +48:  SetStrikethroughStyle
       +52:  SetWordJustification
       +56:  SetCharJustification
       +60:  SetPenColor(const TRgb&)
       +64:  SetPenStyle(TPenStyle)
       +68:  SetPenSize(const TSize&)
       +72:  SetBrushColor(const TRgb&)
       +76:  SetBrushStyle(TBrushStyle)
       +80:  SetBrushOrigin
       +84:  UseBrushPattern
       +88:  DiscardBrushPattern
       +92:  MoveTo
       +96:  MoveBy
       +100: Plot(const TPoint&)
       +104: DrawArc
       +108: DrawLine(const TPoint&, const TPoint&)
       +112..132: DrawLineTo/By/PolyLine/Pie/Ellipse
       +136: DrawRect(const TRect&)
       +140..160: DrawRoundRect/Polygon/Bitmap
       +164: DrawText(const TDesC&, const TPoint&)
       +168: DrawText(const TDesC&, const TRect&, TInt, TTextAlign, TInt)
       +172: DrawText(const TDesC&, const TPoint&, const TDrawTextParam&)
       +176: Reserved()
       CBitmapContext:
       +180: Clear()
       +184: Clear(const TRect&)
       +188: CopyRect(const TPoint&, const TRect&)
       +192: BitBlt(const TPoint&, const CFbsBitmap*)
       +196: BitBlt(const TPoint&, const CFbsBitmap*, const TRect&)
       +200: BitBltMasked(const TPoint&, const CFbsBitmap*, const TRect&, const CFbsBitmap*, TBool)
       +204: SetFaded(TBool)
       +208: SetFadingParameters(TUint8, TUint8) */
    s_gc_vtbl = guest_static_alloc(256);
    uint32_t noop = hle_register_thunk("CFbsBitGc::noop", thunk_noop, NULL);
    for (uint32_t o = 8; o < 240; o += 4) mem_w32(s_gc_vtbl + o, noop);
    mem_w32(s_gc_vtbl + 8,   hle_register_thunk("CFbsBitGc::~", thunk_dtor_generic, NULL));
    mem_w32(s_gc_vtbl + 12,  hle_register_thunk("CFbsBitGc::Device", thunk_gc_device, NULL));
    mem_w32(s_gc_vtbl + 16,  hle_register_thunk("CFbsBitGc::SetOrigin", thunk_gc_set_origin, NULL));
    mem_w32(s_gc_vtbl + 20,  hle_register_thunk("CFbsBitGc::SetDrawMode", thunk_gc_set_draw_mode, NULL));
    mem_w32(s_gc_vtbl + 24,  hle_register_thunk("CFbsBitGc::SetClippingRect", thunk_gc_set_clip_rect, NULL));
    mem_w32(s_gc_vtbl + 28,  hle_register_thunk("CFbsBitGc::CancelClippingRect", thunk_gc_cancel_clip_rect, NULL));
    mem_w32(s_gc_vtbl + 32,  hle_register_thunk("CFbsBitGc::Reset", thunk_gc_reset, NULL));
    mem_w32(s_gc_vtbl + 36,  hle_register_thunk("CFbsBitGc::UseFont", thunk_gc_use_font, NULL));
    mem_w32(s_gc_vtbl + 40,  hle_register_thunk("CFbsBitGc::DiscardFont", thunk_gc_discard_font, NULL));
    mem_w32(s_gc_vtbl + 60,  hle_register_thunk("CFbsBitGc::SetPenColor", thunk_gc_set_pen_color, NULL));
    mem_w32(s_gc_vtbl + 64,  hle_register_thunk("CFbsBitGc::SetPenStyle", thunk_gc_set_pen_style, NULL));
    mem_w32(s_gc_vtbl + 72,  hle_register_thunk("CFbsBitGc::SetBrushColor", thunk_gc_set_brush_color, NULL));
    mem_w32(s_gc_vtbl + 76,  hle_register_thunk("CFbsBitGc::SetBrushStyle", thunk_gc_set_brush_style, NULL));
    mem_w32(s_gc_vtbl + 100, hle_register_thunk("CFbsBitGc::Plot", thunk_gc_plot, NULL));
    mem_w32(s_gc_vtbl + 108, hle_register_thunk("CFbsBitGc::DrawLine", thunk_gc_draw_line, NULL));
    mem_w32(s_gc_vtbl + 136, hle_register_thunk("CFbsBitGc::DrawRect", thunk_gc_draw_rect, NULL));
    mem_w32(s_gc_vtbl + 164, hle_register_thunk("CFbsBitGc::DrawTextPt", thunk_gc_draw_text_pt, NULL));
    mem_w32(s_gc_vtbl + 168, hle_register_thunk("CFbsBitGc::DrawTextBox", thunk_gc_draw_text_box, NULL));
    mem_w32(s_gc_vtbl + 172, hle_register_thunk("CFbsBitGc::DrawTextParam", thunk_gc_draw_text_pt, NULL));
    mem_w32(s_gc_vtbl + 180, hle_register_thunk("CFbsBitGc::Clear", thunk_gc_clear, NULL));
    mem_w32(s_gc_vtbl + 184, hle_register_thunk("CFbsBitGc::ClearRect", thunk_gc_clear_rect, NULL));
    mem_w32(s_gc_vtbl + 192, hle_register_thunk("CFbsBitGc::BitBltPt", thunk_gc_bitblt_pt, NULL));
    mem_w32(s_gc_vtbl + 196, hle_register_thunk("CFbsBitGc::BitBltRect", thunk_gc_bitblt_rect, NULL));
    mem_w32(s_gc_vtbl + 200, hle_register_thunk("CFbsBitGc::BitBltMasked", thunk_gc_bitblt_masked, NULL));

    /* CGraphicsDevice / CFbsScreenDevice vtable */
    s_dev_vtbl = guest_static_alloc(128);
    uint32_t dev_noop = hle_register_thunk("CFbsDevice::noop", thunk_ret0, NULL);
    for (uint32_t o = 8; o < 120; o += 4) mem_w32(s_dev_vtbl + o, dev_noop);
    mem_w32(s_dev_vtbl + 8,  hle_register_thunk("CFbsDevice::~", thunk_dtor_generic, NULL));
    mem_w32(s_dev_vtbl + 12, hle_register_thunk("CFbsDevice::DisplayMode", thunk_dev_display_mode, NULL));
    mem_w32(s_dev_vtbl + 16, hle_register_thunk("CFbsDevice::SizeInPixels", thunk_dev_size_in_pixels, NULL));

    /* CFont vtable (exact gdi.h order!):
       +8  ~CFont, +12 TypeUid, +16 HeightInPixels, +20 AscentInPixels, +24 DescentInPixels,
       +28 CharWidthInPixels, +32 TextWidthInPixels, +36 BaselineOffsetInPixels,
       +40 TextCount(des, w), +44 TextCount(des, w, excess&),
       +48 MaxCharWidthInPixels, +52 MaxNormalCharWidthInPixels */
    s_font_vtbl = guest_static_alloc(96);
    for (uint32_t o = 8; o < 88; o += 4) mem_w32(s_font_vtbl + o, dev_noop);
    mem_w32(s_font_vtbl + 16, hle_register_thunk("CFont::HeightInPixels", thunk_font_height, NULL));
    mem_w32(s_font_vtbl + 20, hle_register_thunk("CFont::AscentInPixels", thunk_font_ascent, NULL));
    mem_w32(s_font_vtbl + 24, hle_register_thunk("CFont::DescentInPixels", thunk_font_descent, NULL));
    mem_w32(s_font_vtbl + 28, hle_register_thunk("CFont::CharWidthInPixels", thunk_font_char_width, NULL));
    mem_w32(s_font_vtbl + 32, hle_register_thunk("CFont::TextWidthInPixels", thunk_font_text_width, NULL));
    mem_w32(s_font_vtbl + 36, hle_register_thunk("CFont::BaselineOffsetInPixels", thunk_font_ascent, NULL));
    mem_w32(s_font_vtbl + 40, hle_register_thunk("CFont::TextCount", thunk_font_text_count, NULL));
    mem_w32(s_font_vtbl + 44, hle_register_thunk("CFont::TextCountEx", thunk_font_text_count, (void *)1));
    mem_w32(s_font_vtbl + 48, hle_register_thunk("CFont::MaxCharWidthInPixels", thunk_font_max_char_width, NULL));
    mem_w32(s_font_vtbl + 52, hle_register_thunk("CFont::MaxNormalCharWidthInPixels", thunk_font_max_char_width, NULL));

    /* CDirectScreenAccess vtable */
    s_dsa_vtbl = guest_static_alloc(32);
    mem_w32(s_dsa_vtbl + 8,  hle_register_thunk("CDirectScreenAccess::~", thunk_dtor_generic, NULL));
    mem_w32(s_dsa_vtbl + 12, hle_register_thunk("CDirectScreenAccess::DoCancel", thunk_noop, NULL));
    mem_w32(s_dsa_vtbl + 16, hle_register_thunk("CDirectScreenAccess::RunL", thunk_noop, NULL));
    mem_w32(s_dsa_vtbl + 20, hle_register_thunk("CDirectScreenAccess::RunError", thunk_ret0, NULL));

    /* CAknKeySoundSystem dummy vtable */
    s_keysnd_vtbl = guest_static_alloc(32);
    for (uint32_t o = 8; o < 28; o += 4) mem_w32(s_keysnd_vtbl + o, noop);

    /* Allocate Symbian singletons in guest static RAM */
    g_rt.screen_dev_addr = guest_static_alloc(64);
    mem_w32(g_rt.screen_dev_addr + 0, s_dev_vtbl);

    g_rt.system_gc_addr = guest_static_alloc(64);
    mem_w32(g_rt.system_gc_addr + 0, s_gc_vtbl);
    mem_w32(g_rt.system_gc_addr + 4, 0); /* 0 = direct screen */
    mem_w32(g_rt.system_gc_addr + 12, 0x00FFFFFFu);
    mem_w32(g_rt.system_gc_addr + 48, 1);

    g_rt.window_addr = guest_static_alloc(32);

    g_rt.font_latin_plain12 = guest_static_alloc(32);
    mem_w32(g_rt.font_latin_plain12 + 0, s_font_vtbl);
    mem_w32(g_rt.font_latin_plain12 + 4, 11);
    mem_w32(g_rt.font_latin_plain12 + 8, 9);
    mem_w32(g_rt.font_latin_plain12 + 12, 0);

    g_rt.font_latin_bold12 = guest_static_alloc(32);
    mem_w32(g_rt.font_latin_bold12 + 0, s_font_vtbl);
    mem_w32(g_rt.font_latin_bold12 + 4, 12);
    mem_w32(g_rt.font_latin_bold12 + 8, 10);
    mem_w32(g_rt.font_latin_bold12 + 12, 1);

    g_rt.font_latin_bold19 = guest_static_alloc(32);
    mem_w32(g_rt.font_latin_bold19 + 0, s_font_vtbl);
    mem_w32(g_rt.font_latin_bold19 + 4, 18);
    mem_w32(g_rt.font_latin_bold19 + 8, 15);
    mem_w32(g_rt.font_latin_bold19 + 12, 2);

    /* CCoeEnv singleton:
       +0x18: iAppUi
       +0x1C: RFs iFsSession (= 1)
       +0x20: RWsSession iWsSession
       +0x34: iSystemGc
       +0x38: iNormalFont
       +0x3C: iScreen (verified from 0x10023948!) */
    g_rt.coe_env_addr = guest_static_alloc(256);
    mem_w32(g_rt.coe_env_addr + 0x1C, 1);
    mem_w32(g_rt.coe_env_addr + 0x20, 1);
    mem_w32(g_rt.coe_env_addr + 0x34, g_rt.system_gc_addr);
    mem_w32(g_rt.coe_env_addr + 0x38, g_rt.font_latin_plain12);
    mem_w32(g_rt.coe_env_addr + 0x3C, g_rt.screen_dev_addr);
}

bool hle_gfx(Cpu *cpu, const char *dll, int ord, const char *name) {
    (void)name;
    uint32_t *r = cpu->r;

    if (strcmp(dll, "HAL") == 0) {
        if (ord == 1) { /* HAL::Get(HALData::TAttribute, int& aValue) */
            uint32_t attr = r[0], outp = r[1];
            int32_t val = 0;
            switch (attr) {
                case 5:  val = 0x101FB2B0; break; /* EMachineUid = N-Gage QD */
                case 16: val = 16 * 1024 * 1024; break; /* EMemoryRAMFree = 16 MB (> 7 MB check!) */
                case 15: val = 16 * 1024 * 1024; break; /* EMemoryRAM */
                case 29: val = SCREEN_W; break; /* EDisplayXPixels */
                case 30: val = SCREEN_H; break; /* EDisplayYPixels */
                case 33: val = 4096; break; /* EDisplayColors */
                default: val = 0; break;
            }
            mem_w32(outp, (uint32_t)val);
            r[0] = 0;
            return true;
        }
    }

    if (strcmp(dll, "FBSCLI") == 0) {
        switch (ord) {
            case 135: /* CFbsBitmap::CFbsBitmap() */
                mem_w32(r[0] + 0, s_bitmap_vtbl);
                mem_w32(r[0] + 4, 0);
                mem_w32(r[0] + 8, 0);
                mem_w32(r[0] + 12, EColor4K);
                mem_w32(r[0] + 16, 0);
                mem_w32(r[0] + 20, 0);
                return true;
            case 16: { /* CFbsBitmap::Create(const TSize&, TDisplayMode) */
                uint32_t bmp = r[0];
                int w = (int)mem_r32(r[1] + 0);
                int h = (int)mem_r32(r[1] + 4);
                int mode = (int)r[2];
                uint32_t bpp = bitmap_bpp_bytes(mode);
                uint32_t stride = ((uint32_t)w * bpp + 3u) & ~3u;
                uint32_t oldp = mem_r32(bmp + 16);
                if (oldp) guest_free(oldp);
                uint32_t pix = guest_alloc_zero(stride * (uint32_t)h);
                mem_w32(bmp + 4, (uint32_t)w);
                mem_w32(bmp + 8, (uint32_t)h);
                mem_w32(bmp + 12, (uint32_t)mode);
                mem_w32(bmp + 16, pix);
                mem_w32(bmp + 20, stride);
                fprintf(stderr, "[GFX] CFbsBitmap::Create(%dx%d, mode=%d) -> pix=0x%08X stride=%u\n",
                        w, h, mode, pix, stride);
                if (w == SCREEN_W && h == SCREEN_H) {
                    g_rt.screen_fb_guest = bmp;
                    g_rt.screen_display_mode = mode;
                }
                r[0] = 0;
                return true;
            }
            case 17: /* CFbsBitmap::DataAddress() const */
                r[0] = mem_r32(r[0] + 16);
                return true;
            case 21: /* CFbsBitmap::DisplayMode() const */
                r[0] = mem_r32(r[0] + 12);
                return true;
            case 110: { /* CFbsBitmap::SizeInPixels() const -> hidden ret in r0, this in r1 */
                uint32_t ret = r[0], bmp = r[1];
                mem_w32(ret + 0, mem_r32(bmp + 4));
                mem_w32(ret + 4, mem_r32(bmp + 8));
                r[0] = ret;
                return true;
            }
            case 76: /* CFbsBitmap::Load(const TDesC16&, long id, int) */
                /* Return blank bitmap if an MBM is loaded */
                mem_w32(r[0] + 4, SCREEN_W);
                mem_w32(r[0] + 8, SCREEN_H);
                mem_w32(r[0] + 12, EColor4K);
                if (!mem_r32(r[0] + 16)) {
                    mem_w32(r[0] + 16, guest_alloc_zero(SCREEN_W * SCREEN_H * 2));
                    mem_w32(r[0] + 20, SCREEN_W * 2);
                }
                r[0] = 0;
                return true;
        }
    }

    if (strcmp(dll, "WS32") == 0) {
        switch (ord) {
            case 289: /* CWsBitmap::CWsBitmap(RWsSession&) */
                mem_w32(r[0] + 0, s_bitmap_vtbl);
                mem_w32(r[0] + 4, 0);
                mem_w32(r[0] + 8, 0);
                mem_w32(r[0] + 12, EColor4K);
                mem_w32(r[0] + 16, 0);
                mem_w32(r[0] + 20, 0);
                return true;
            case 58: { /* CWsBitmap::Create(const TSize&, TDisplayMode) */
                uint32_t bmp = r[0];
                int w = (int)mem_r32(r[1] + 0), h = (int)mem_r32(r[1] + 4), mode = (int)r[2];
                uint32_t stride = ((uint32_t)w * bitmap_bpp_bytes(mode) + 3u) & ~3u;
                uint32_t pix = guest_alloc_zero(stride * (uint32_t)h);
                mem_w32(bmp + 4, (uint32_t)w);
                mem_w32(bmp + 8, (uint32_t)h);
                mem_w32(bmp + 12, (uint32_t)mode);
                mem_w32(bmp + 16, pix);
                mem_w32(bmp + 20, stride);
                fprintf(stderr, "[GFX] CWsBitmap::Create(%dx%d, mode=%d) -> pix=0x%08X\n", w, h, mode, pix);
                if (w == SCREEN_W && h == SCREEN_H) {
                    g_rt.screen_fb_guest = bmp;
                    g_rt.screen_display_mode = mode;
                }
                r[0] = 0;
                return true;
            }
            case 245: { /* RWindowBase::Size() const -> hidden ret in r0, this in r1 */
                uint32_t ret = r[0];
                mem_w32(ret + 0, SCREEN_W);
                mem_w32(ret + 4, SCREEN_H);
                r[0] = ret;
                return true;
            }
            case 348: { /* CDirectScreenAccess::NewL(RWsSession&, CWsScreenDevice&, RWindowBase&, MDirectScreenAccess&) */
                uint32_t dsa = guest_alloc_zero(128);
                mem_w32(dsa + 0, s_dsa_vtbl);
                /* Exact w32std.h offsets after CActive (24 bytes = 0x18):
                   +0x18: CFbsBitGc* iGc
                   +0x1C: CFbsScreenDevice* iScreenDevice
                   +0x20: RRegion* iDrawingRegion */
                uint32_t dsa_gc = guest_alloc_zero(64);
                mem_w32(dsa_gc + 0, s_gc_vtbl);
                mem_w32(dsa_gc + 4, 0); /* 0 = screen! */
                mem_w32(dsa_gc + 12, 0x00FFFFFFu);
                mem_w32(dsa_gc + 48, 1);
                mem_w32(dsa + 0x18, dsa_gc);
                mem_w32(dsa + 0x1C, g_rt.screen_dev_addr);
                mem_w32(dsa + 0x20, guest_alloc_zero(32));
                g_rt.dsa_addr = dsa;
                r[0] = dsa;
                fprintf(stderr, "[GFX] CDirectScreenAccess::NewL -> 0x%08X (gc=0x%08X dev=0x%08X)\n",
                        dsa, dsa_gc, g_rt.screen_dev_addr);
                return true;
            }
            case 350: /* CDirectScreenAccess::StartL() */
                return true;
        }
    }

    if (strcmp(dll, "BITGDI") == 0) {
        switch (ord) {
            case 86: { /* CFbsBitmapDevice::NewL(CFbsBitmap*) */
                uint32_t dev = guest_alloc_zero(32);
                mem_w32(dev + 0, s_dev_vtbl);
                mem_w32(dev + 4, r[0]); /* associated CFbsBitmap* */
                r[0] = dev;
                return true;
            }
            case 23: { /* CFbsDevice::CreateContext(CFbsBitGc*&) */
                uint32_t gc = guest_alloc_zero(64);
                mem_w32(gc + 0, s_gc_vtbl);
                mem_w32(gc + 4, mem_r32(r[0] + 4)); /* target CFbsBitmap* (or 0 for screen) */
                mem_w32(gc + 12, 0x00FFFFFFu);
                mem_w32(gc + 48, 1);
                mem_w32(r[1], gc);
                r[0] = 0;
                return true;
            }
            case 136: /* CFbsScreenDevice::Update() */
                if (g_rt.screen_fb_guest && !g_rt.frame_dirty) {
                    rt_present_bitmap(g_rt.screen_fb_guest);
                }
                return true;
            case 111: /* CFbsBitGc::SetClippingRegion */
            case 112: /* CFbsBitGc::SetDitherOrigin */
            case 120: /* CFbsBitGc::SetShadowMode */
            case 123: /* CFbsBitGc::SetUserDisplayMode */
                r[0] = 0;
                return true;
        }
    }

    if (strcmp(dll, "CONE") == 0) {
        switch (ord) {
            case 223: /* CCoeEnv::Static() */
                r[0] = g_rt.coe_env_addr;
                return true;
            case 272: { /* CCoeEnv::Static(TUid) */
                uint32_t uid = r[0];
                for (int i = 0; i < s_num_coe_statics; i++) {
                    if (s_coe_statics[i].uid == uid) { r[0] = s_coe_statics[i].obj; return true; }
                }
                r[0] = 0;
                return true;
            }
            case 273: { /* CCoeStatic::CCoeStatic(TUid, TScope) */
                uint32_t obj = r[0], uid = r[1];
                for (int i = 0; i < s_num_coe_statics; i++) {
                    if (s_coe_statics[i].uid == uid) { s_coe_statics[i].obj = obj; return true; }
                }
                if (s_num_coe_statics < MAX_COE_STATICS) {
                    s_coe_statics[s_num_coe_statics].uid = uid;
                    s_coe_statics[s_num_coe_statics].obj = obj;
                    s_num_coe_statics++;
                }
                return true;
            }
            case 271: { /* CCoeStatic::~CCoeStatic() */
                uint32_t obj = r[0];
                for (int i = 0; i < s_num_coe_statics; i++) {
                    if (s_coe_statics[i].obj == obj) { s_coe_statics[i].uid = 0; s_coe_statics[i].obj = 0; }
                }
                if (r[1] & 1) guest_free(obj);
                return true;
            }
            case 15: { /* CCoeEnv::AllocReadResourceAsDes16LC(int resId) const */
                uint32_t hb = hle_rsc_read_des16((int)r[1]);
                cpu->cleanup[cpu->cleanup_depth++] = (CleanupItem){ 1, hb };
                r[0] = hb;
                return true;
            }
            case 12: /* CCoeAppUi::AddToStackL(CCoeControl*, int, int) */
                g_rt.main_control_addr = r[1];
                return true;
            case 167: /* CCoeAppUi::RemoveFromStack(CCoeControl*) */
                if (g_rt.main_control_addr == r[1]) g_rt.main_control_addr = 0;
                return true;
            case 231: /* CCoeControl::Window() const */
                r[0] = g_rt.window_addr;
                return true;
            case 236: /* CCoeControl::CCoeControl() */
                return true;
            case 232: /* CCoeControl::~CCoeControl() */
                if (r[1] & 1) guest_free(r[0]);
                return true;
            case 3:   /* ActivateL */
            case 40:  /* CreateWindowL */
            case 53:  /* DrawNow */
            case 54:  /* Draw */
            case 66:  /* FocusChanged */
            case 138: /* MakeVisible */
            case 147: /* PositionChanged */
            case 153: /* PrepareForFocusLossL */
            case 276: /* PrepareForFocusGainL */
            case 185: /* SetAdjacent */
            case 187: /* SetAndDrawFocus */
            case 197: /* SetContainerWindowL */
            case 200: /* SetDimmed */
            case 201: /* SetExtentToWholeScreen */
            case 203: /* SetFocus */
            case 208: /* SetNeighbor */
            case 214: /* SetRect */
            case 221: /* SizeChanged */
            case 84:  /* HandlePointerBufferReadyL */
            case 85:  /* HandlePointerEventL */
            case 87:  /* HandleResourceChange */
            case 90:  /* HandleSwitchOnEventL */
            case 72:  /* GetColorUseListL */
            case 74:  /* GetHelpContext */
            case 173: /* WriteInternalStateL */
            case 177: /* Reserved_2 */
            case 255: case 256: case 292: case 293:
                return true;
            case 33:  /* CountComponentControls */
            case 28:  /* ComponentControl */
            case 95:  /* HasBorder */
            case 143: /* OfferKeyEventL -> EKeyWasNotConsumed (0) */
            case 82:  /* HandleKeyEventL */
            case 96:  /* HelpContextL */
            case 312: /* MopNext */
                r[0] = 0;
                return true;
            case 100: case 101: /* InputCapabilities -> hidden ret r0 */
                mem_w32(r[0], 0); mem_w32(r[0] + 4, 0); mem_w32(r[0] + 8, 0);
                return true;
            case 139: /* MinimumSize -> hidden ret r0 */
                mem_w32(r[0], SCREEN_W); mem_w32(r[0] + 4, SCREEN_H);
                return true;
            case 314: /* MopSupplyObject -> TTypeUid::Null() {0,0} hidden ret r0 */
                mem_w32(r[0], 0); mem_w32(r[0] + 4, 0);
                return true;
        }
    }

    if (strcmp(dll, "AVKON") == 0) {
        switch (ord) {
            case 875: r[0] = g_rt.font_latin_bold12; return true;
            case 878: r[0] = g_rt.font_latin_bold19; return true;
            case 880: r[0] = g_rt.font_latin_plain12; return true;
            case 874: { /* CAknAppUi::KeySounds() */
                if (!s_keysnd_obj) { s_keysnd_obj = guest_static_alloc(16); mem_w32(s_keysnd_obj, s_keysnd_vtbl); }
                r[0] = s_keysnd_obj;
                return true;
            }
            case 63:   /* BaseConstructL */
            case 757:  /* HandleForegroundEventL */
            case 802:  /* HandleStatusPaneSizeChange */
            case 803:  /* HandleSystemEventL */
            case 805:  /* HandleViewDeactivation */
            case 808:  /* HandleWsEventL */
            case 1213: /* PopContext */
            case 1234: /* PreDocConstructL */
            case 1254: /* PrepareToExit */
            case 1267: /* ProcessCommandL */
            case 1272: /* PushContextL */
            case 1348: /* Reserved_MtsmObject */
            case 1352: /* Reserved_MtsmPosition */
            case 1529: /* SetKeyBlockMode */
                return true;
            case 750:  /* HandleError */
                r[0] = 0;
                return true;
            case 2048: /* ~CAknAppUi */
                if (r[1] & 1) guest_free(r[0]);
                return true;
        }
    }

    if (strcmp(dll, "EIKCORE") == 0) {
        switch (ord) {
            case 222: /* CEikApplication::CEikApplication() */
            case 219: /* CEikDocument::CEikDocument(CEikApplication&) */
            case 224: /* CEikAppUi::CEikAppUi() */
                return true;
            case 213: case 214: /* ~CEikDocument, ~CEikApplication */
                if (r[1] & 1) guest_free(r[0]);
                return true;
            case 233: { /* CEikAppUi::ApplicationRect() const -> hidden ret in r0, this in r1 */
                uint32_t ret = r[0];
                mem_w32(ret + 0, 0);
                mem_w32(ret + 4, 0);
                mem_w32(ret + 8, SCREEN_W);
                mem_w32(ret + 12, SCREEN_H);
                r[0] = ret;
                return true;
            }
            case 17: /* CEikAppUi::Application() const */
                r[0] = g_rt.app_addr;
                return true;
            case 67: /* CEikAppUi::Exit() */
                fprintf(stderr, "[APP] CEikAppUi::Exit() called!\n");
                g_rt.quit_requested = true;
                return true;
            case 10: { /* CEikonEnv::AlertWin(const TDesC16&, const TDesC16&) */
                char s1[256], s2[256];
                des16_to_cstr(r[1], s1, sizeof(s1));
                des16_to_cstr(r[2], s2, sizeof(s2));
                fprintf(stderr, "[ALERTWIN] \"%s\" / \"%s\"\n", s1, s2);
                return true;
            }
            case 151: { /* CEikApplication::ResourceFileName() const -> TBuf<256> hidden ret r0 */
                uint32_t ret = r[0];
                mem_w32(ret + 0, (DES_BUF << 28) | 0);
                mem_w32(ret + 4, 256);
                des16_copy_cstr(ret, "C:\\SYSTEM\\APPS\\6R45\\6R45_1.RSC");
                r[0] = ret;
                return true;
            }
            default:
                r[0] = 0;
                return true;
        }
    }

    if (strcmp(dll, "EIKCOCTL") == 0) {
        /* CEikEdwin text editor (used for player name input in Arena/multiplayer) */
        switch (ord) {
            case 1188: /* CEikEdwin::CEikEdwin() */
                return true;
            case 1132: /* ~CEikEdwin */
                if (r[1] & 1) guest_free(r[0]);
                return true;
            case 340: /* CEikEdwin::GetText(TDes16&) const */
                des16_copy_cstr(r[1], "PLAYER");
                return true;
            case 339: /* CEikEdwin::GetTextInHBufL() const */
                r[0] = hbufc16_new_cstr("PLAYER");
                return true;
            default:
                r[0] = 0;
                return true;
        }
    }

    if (strcmp(dll, "GDI") == 0) {
        if (ord == 181) { /* CFont::MeasureText(const TDesC16&, input*, output*) const */
            uint32_t font = r[0], des = r[1], in_p = r[2], out_p = r[3];
            int style = font ? (int)mem_r32(font + 12) : 0;
            uint32_t len = des_len(des), data = des_data_addr(des);
            uint32_t start = 0, end = len;
            int max_adv = 0x7FFFFFFF;
            if (in_p) {
                int s = (int32_t)mem_r32(in_p + 0);
                int e = (int32_t)mem_r32(in_p + 4);
                int ma = (int32_t)mem_r32(in_p + 12);
                if (s > 0 && (uint32_t)s < len) start = (uint32_t)s;
                if (e >= 0 && (uint32_t)e < end) end = (uint32_t)e;
                if (ma > 0) max_adv = ma;
            }
            int adv = 0;
            uint32_t chars = 0, spaces = 0;
            for (uint32_t i = start; i < end; i++) {
                uint16_t ch = mem_r16(data + i * 2);
                int ca = font_char_advance(ch, style);
                if (adv + ca > max_adv) break;
                adv += ca;
                chars++;
                if (ch == ' ') spaces++;
            }
            if (out_p) {
                uint32_t h = font ? mem_r32(font + 4) : 12u;
                uint32_t asc = font ? mem_r32(font + 8) : 10u;
                mem_w32(out_p + 0, chars);
                mem_w32(out_p + 4, chars);
                mem_w32(out_p + 8, chars);
                mem_w32(out_p + 12, spaces);
                /* iBounds (TRect): (0, -ascent, adv, h - ascent) */
                mem_w32(out_p + 16, 0);
                mem_w32(out_p + 20, (uint32_t)(-(int32_t)asc));
                mem_w32(out_p + 24, (uint32_t)adv);
                mem_w32(out_p + 28, h - asc);
                /* iMaxGlyphSize */
                mem_w32(out_p + 32, (style == 2) ? 12u : 7u);
                mem_w32(out_p + 36, h);
            }
            r[0] = (uint32_t)adv;
            return true;
        }
    }

    if (strcmp(dll, "EGUL") == 0 || strcmp(dll, "APPARC") == 0) {
        if (strcmp(dll, "APPARC") == 0 && ord == 3) {
            /* CApaApplication::AppFullName() const -> TBuf<256> hidden ret r0 */
            uint32_t ret = r[0];
            mem_w32(ret + 0, (DES_BUF << 28) | 0);
            mem_w32(ret + 4, 256);
            des16_copy_cstr(ret, "C:\\SYSTEM\\APPS\\6R45\\6R45_1.APP");
            r[0] = ret;
            return true;
        }
        r[0] = 0;
        return true;
    }

    return false;
}
