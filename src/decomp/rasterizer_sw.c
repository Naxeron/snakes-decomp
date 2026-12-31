/*
 * Clean-room C decompilation of Snakes (6r45_1.app) Software 3D Rasterizer
 * (0x1006F980..0x1007D9FB).
 *
 * Framebuffer format: 176x208 16-bit RGB444 (0x0RGB, stride 352 = 0x160 bytes).
 * Z-buffer format:    176x208 int32_t (stride 704 = 0x2C0 bytes).
 * Edge table format:  208 rows x 40 bytes (20B left vert + 20B right vert);
 *                     header metadata stored in row 0 unused fields (+4=ymin, +0xC=color, +0x10=height).
 */
#include "rasterizer_sw.h"
#include "../runtime/mem.h"
#include "../runtime/hooks.h"

extern void recomp_call(Cpu *cpu, uint32_t addr);

#define FB_STRIDE_PX        176
#define FB_STRIDE_BYTES     0x160u
#define ZB_STRIDE_BYTES     0x2C0u
#define EDGE_ROW_BYTES      0x28u

#define IMP_LATIN_PLAIN_12  0x10092BFCu
#define IMP_LATIN_BOLD_12   0x10092C0Cu
#define IMP_LATIN_BOLD_19   0x10092C1Cu
#define IMP_TPTRC16_CTOR    0x1009378Cu
#define IMP_TRECT_CTOR      0x1009379Cu
#define IMP_TPOINT_SETXY    0x100937ACu
#define IMP_BITMAP_DATA     0x10093A1Cu
#define IMP_FONT_MEASURE    0x10093A2Cu

#define FN_OUTCODE_3D       0x1002CD34u
#define FN_SORT_DL          0x1006DE24u
#define FN_POST_FADE        0x1006E0D0u
#define FN_SPRITE_DRAW      0x1008CDD0u

/* ================= Fixed-Point Helpers (Bit-Exact with ARMv4T) ================= */
static inline int32_t fp12_round(int32_t v) {
    /* Exact match for: asrs r, r, #0xc ; addhs r, r, #1 */
    int32_t q = v >> 12;
    if (v & 0x800) q += 1;
    return q;
}

static inline int32_t fp12_trunc(int32_t v) {
    /* Exact match for: movs r, v ; submi r, r, #1 ; asr r, r, #12 ; addmi r, r, #1 */
    if (v < 0) return ((v - 1) >> 12) + 1;
    return v >> 12;
}

static inline int32_t fp12_mul(int32_t a, int32_t b) {
    return (int32_t)(((int64_t)a * (int64_t)b) >> 12);
}

static inline int32_t fp18_mul(int32_t a, int32_t b) {
    return (int32_t)(((int64_t)a * (int64_t)b) >> 18);
}

static inline int32_t fp30_mul(int32_t a, int32_t b) {
    return (int32_t)(((int64_t)a * (int64_t)b) >> 30);
}

static inline int32_t div_s32(int32_t num, int32_t den) {
    return den ? (num / den) : 0;
}

static inline int32_t iabs32(int32_t v) {
    return v < 0 ? -v : v;
}

static uint32_t compute_outcode_xyz(Cpu *cpu, uint32_t rend, int32_t x, int32_t y, int32_t z) {
    cpu->r[13] -= 16u;
    uint32_t tmp = cpu->r[13];
    mem_w32(tmp + 0u, (uint32_t)x);
    mem_w32(tmp + 4u, (uint32_t)y);
    mem_w32(tmp + 8u, 0);
    mem_w32(tmp + 12u, (uint32_t)z);
    cpu->r[0] = rend;
    cpu->r[1] = tmp;
    recomp_call(cpu, FN_OUTCODE_3D);
    cpu->r[13] += 16u;
    return cpu->r[0];
}

typedef struct RastVert {
    int32_t  x, y, z;
    uint32_t col;
    uint32_t outcode;
} RastVert;

static inline void read_vert20(uint32_t addr, RastVert *v) {
    v->x       = (int32_t)mem_r32(addr + 0u);
    v->y       = (int32_t)mem_r32(addr + 4u);
    v->z       = (int32_t)mem_r32(addr + 8u);
    v->col     = mem_r32(addr + 12u);
    v->outcode = mem_r32(addr + 16u);
}

static inline void write_vert20(uint32_t addr, const RastVert *v) {
    mem_w32(addr + 0u,  (uint32_t)v->x);
    mem_w32(addr + 4u,  (uint32_t)v->y);
    mem_w32(addr + 8u,  (uint32_t)v->z);
    mem_w32(addr + 12u, v->col);
    mem_w32(addr + 16u, v->outcode);
}

static inline void copy_vert20(uint32_t dst, uint32_t src) {
    for (uint32_t i = 0; i < 5; i++) {
        mem_w32(dst + i * 4u, mem_r32(src + i * 4u));
    }
}

/* =========================================================================
 * Tiny Handlers (0x10073CF4..0x10073D04, 0x10078BBC, 0x10078BCC)
 * ========================================================================= */
bool decomp_rast_noop(Cpu *cpu) {
    (void)cpu;
    return true;
}

bool decomp_rast_skip_quad(Cpu *cpu) {
    uint32_t pp = cpu->r[1];
    mem_w32(pp, mem_r32(pp) + 0x50u);
    return true;
}

bool decomp_rast_skip_hex(Cpu *cpu) {
    uint32_t pp = cpu->r[1];
    mem_w32(pp, mem_r32(pp) + 0x78u);
    return true;
}

/* =========================================================================
 * 0x1006F980: CRenderer::FlushDisplayList()
 * ========================================================================= */
bool decomp_rast_flush_display_list(Cpu *cpu) {
    if (hook_render_display_list(cpu)) {
        return true;
    }

    uint32_t rend = cpu->r[0];

    /* Refresh CFbsBitmap pixel buffer pointer */
    cpu->r[0] = mem_r32(rend + 0x270u);
    recomp_call(cpu, IMP_BITMAP_DATA);
    mem_w32(rend + 0x274u, cpu->r[0]);

    /* Clear screen/Z-buffer and sort display list */
    cpu->r[0] = rend;
    recomp_call(cpu, FN_SORT_DL);

    /* Optional background callback */
    uint32_t bg_cb = mem_r32(rend + 0x28Cu);
    if (bg_cb != 0) {
        uint32_t vtbl = mem_r32(bg_cb + 0x0Cu);
        uint32_t fn = mem_r32(vtbl + 0x14u);
        cpu->r[0] = bg_cb;
        cpu->r[1] = rend;
        recomp_call(cpu, fn);
    }

    uint32_t list_ptr = mem_r32(rend + 0x240u);
    uint32_t pkt = mem_r32(list_ptr);
    if (pkt == 0) {
        return true;
    }
    list_ptr += 4u;

    /* Scratch guest stack frame for cur_ptr, TRect, TPtrC16, TPoint, TRgb */
    cpu->r[13] -= 0x40u;
    uint32_t sp = cpu->r[13];
    uint32_t slot_trgb  = sp + 0x14u;
    uint32_t slot_pt    = sp + 0x18u;
    uint32_t slot_des   = sp + 0x20u;
    uint32_t slot_ptr   = sp + 0x28u;
    uint32_t slot_rect  = sp + 0x2Cu;

    while (pkt != 0) {
        uint32_t op_raw = mem_r32(pkt + 4u);
        uint32_t pay = pkt + 8u;
        mem_w32(slot_ptr, pay);

        uint32_t op = op_raw - 0x70000001u;
        switch (op) {
            case 0: case 2:
                cpu->r[0] = rend; cpu->r[1] = slot_ptr;
                recomp_call(cpu, 0x1007B7E8u);
                break;
            case 1: case 3:
                cpu->r[0] = rend; cpu->r[1] = slot_ptr;
                recomp_call(cpu, 0x1007BEB8u);
                break;
            case 5:
                cpu->r[0] = rend; cpu->r[1] = slot_ptr;
                recomp_call(cpu, 0x100771D8u);
                break;
            case 6:
                cpu->r[0] = rend; cpu->r[1] = slot_ptr;
                recomp_call(cpu, 0x10078510u);
                break;
            case 8:
                cpu->r[0] = rend; cpu->r[1] = slot_ptr;
                recomp_call(cpu, 0x1007989Cu);
                break;
            case 9:
                cpu->r[0] = rend; cpu->r[1] = slot_ptr;
                recomp_call(cpu, 0x1007A420u);
                break;
            case 11:
                cpu->r[0] = rend; cpu->r[1] = slot_ptr;
                recomp_call(cpu, 0x100752F4u);
                break;
            case 12:
                cpu->r[0] = rend; cpu->r[1] = slot_ptr;
                recomp_call(cpu, 0x100768A0u);
                break;
            case 13:
                cpu->r[0] = rend; cpu->r[1] = slot_ptr;
                recomp_call(cpu, 0x10073110u);
                break;
            case 14: {
                /* 3x3 Z-buffered point sprite */
                uint32_t p = mem_r32(slot_ptr);
                int32_t px = fp12_trunc((int32_t)mem_r32(p + 0u));
                int32_t py = fp12_trunc((int32_t)mem_r32(p + 4u));
                int32_t pz = fp12_trunc((int32_t)mem_r32(p + 8u));
                uint16_t col = (uint16_t)mem_r32(p + 12u);
                uint32_t zbuf = mem_r32(rend + 0x248u);
                uint32_t fb   = mem_r32(rend + 0x274u);
                for (int32_t dy = -1; dy <= 1; dy++) {
                    for (int32_t dx = -1; dx <= 1; dx++) {
                        int32_t idx = (py + dy) * FB_STRIDE_PX + (px + dx);
                        uint32_t zoff = zbuf + (uint32_t)idx * 4u;
                        if ((int32_t)mem_r32(zoff) > pz) {
                            mem_w32(zoff, (uint32_t)pz);
                            mem_w16(fb + (uint32_t)idx * 2u, col);
                        }
                    }
                }
                mem_w32(slot_ptr, p + 0x14u);
                break;
            }
            case 15:
                cpu->r[0] = rend; cpu->r[1] = slot_ptr;
                recomp_call(cpu, 0x1007CF24u);
                break;
            case 16:
                cpu->r[0] = rend; cpu->r[1] = slot_ptr;
                recomp_call(cpu, 0x1007D35Cu);
                break;
            case 17:
                cpu->r[0] = rend; cpu->r[1] = slot_ptr;
                recomp_call(cpu, 0x1007C554u);
                break;
            case 18:
                cpu->r[0] = rend; cpu->r[1] = slot_ptr;
                recomp_call(cpu, 0x10078BBCu);
                break;
            case 19:
                cpu->r[0] = rend; cpu->r[1] = slot_ptr;
                recomp_call(cpu, 0x10073D00u);
                break;
            case 20:
                cpu->r[0] = rend; cpu->r[1] = slot_ptr;
                recomp_call(cpu, 0x10073CF4u);
                break;
            case 21:
                cpu->r[0] = rend; cpu->r[1] = slot_ptr;
                recomp_call(cpu, 0x1007CA1Cu);
                break;
            case 22:
                cpu->r[0] = rend; cpu->r[1] = slot_ptr;
                recomp_call(cpu, 0x10078BCCu);
                break;
            case 23:
                cpu->r[0] = rend; cpu->r[1] = slot_ptr;
                recomp_call(cpu, 0x10073D04u);
                break;
            case 24:
                cpu->r[0] = rend; cpu->r[1] = slot_ptr;
                recomp_call(cpu, 0x10073CF8u);
                break;
            case 26: {
                /* Symbian CFont / CFbsBitGc text draw */
                uint32_t p = mem_r32(slot_ptr);
                int32_t fid = (int32_t)mem_r32(p + 0x14u);
                if (fid == 1)      recomp_call(cpu, IMP_LATIN_BOLD_12);
                else if (fid == 2) recomp_call(cpu, IMP_LATIN_BOLD_19);
                else               recomp_call(cpu, IMP_LATIN_PLAIN_12);
                uint32_t font = cpu->r[0];

                uint32_t gc = mem_r32(rend + 0x284u);
                cpu->r[0] = gc;
                cpu->r[1] = font;
                recomp_call(cpu, mem_r32(mem_r32(gc) + 0x24u)); /* UseFont */

                int32_t draw_x = (int32_t)mem_r32(p + 0x00u);
                int32_t draw_y = (int32_t)mem_r32(p + 0x0Cu);

                cpu->r[0] = slot_des;
                cpu->r[1] = p + 0x24u;
                cpu->r[2] = mem_r32(p + 0x20u);
                recomp_call(cpu, IMP_TPTRC16_CTOR);

                cpu->r[0] = font;
                cpu->r[1] = slot_des;
                cpu->r[2] = 0;
                cpu->r[3] = 0;
                recomp_call(cpu, IMP_FONT_MEASURE);
                int32_t text_w = (int32_t)cpu->r[0];

                int32_t box_w = (int32_t)mem_r32(p + 0x04u);
                if (box_w != 0) {
                    int32_t align = (int32_t)mem_r32(p + 0x18u);
                    if (align == 0)      draw_x += (box_w - text_w) >> 1;
                    else if (align == 2) draw_x += (box_w - text_w);
                }

                int32_t overflow = text_w - box_w;
                int32_t scroll_off = 0;
                if (overflow > 0) {
                    cpu->r[0] = font;
                    recomp_call(cpu, mem_r32(mem_r32(font) + 0x34u)); /* MaxNormalCharWidthInPixels */
                    int32_t period = text_w + (int32_t)cpu->r[0];
                    int32_t scroll_val = (int32_t)mem_r32(p + 0x08u);
                    scroll_off = period ? (scroll_val % period) : 0;
                }
                draw_x -= scroll_off;

                int32_t box_h = (int32_t)mem_r32(p + 0x10u);
                if (box_h != 0) {
                    cpu->r[0] = font;
                    recomp_call(cpu, mem_r32(mem_r32(font) + 0x10u)); /* AscentInPixels / Height */
                    draw_y += (box_h - (int32_t)cpu->r[0]) >> 1;
                }
                cpu->r[0] = font;
                recomp_call(cpu, mem_r32(mem_r32(font) + 0x10u));
                draw_y += (int32_t)cpu->r[0];

                mem_w32(slot_pt + 0u, (uint32_t)draw_x);
                mem_w32(slot_pt + 4u, (uint32_t)draw_y);

                /* TRect(box_x, box_y, box_x + box_w, box_y + box_h) */
                int32_t rx0 = (int32_t)mem_r32(p + 0x00u);
                int32_t ry0 = (int32_t)mem_r32(p + 0x0Cu);
                int32_t rx1 = rx0 + (int32_t)mem_r32(p + 0x04u);
                int32_t ry1 = ry0 + (int32_t)mem_r32(p + 0x10u);
                mem_w32(sp + 0u, (uint32_t)ry1);
                cpu->r[0] = slot_rect;
                cpu->r[1] = (uint32_t)rx0;
                cpu->r[2] = (uint32_t)ry0;
                cpu->r[3] = (uint32_t)rx1;
                recomp_call(cpu, IMP_TRECT_CTOR);

                /* SetPenColor(TRgb from RGB444) */
                uint32_t c12 = mem_r32(p + 0x1Cu);
                uint32_t trgb = ((c12 & 0x0F0u) << 8) | ((c12 & 0xF00u) >> 4) | ((c12 & 0x00Fu) << 20);
                mem_w32(slot_trgb, trgb);
                gc = mem_r32(rend + 0x284u);
                cpu->r[0] = gc;
                cpu->r[1] = slot_trgb;
                recomp_call(cpu, mem_r32(mem_r32(gc) + 0x3Cu)); /* SetPenColor */

                if (overflow > 0) {
                    gc = mem_r32(rend + 0x284u);
                    cpu->r[0] = gc;
                    cpu->r[1] = slot_rect;
                    recomp_call(cpu, mem_r32(mem_r32(gc) + 0x18u)); /* SetClippingRect */
                }

                gc = mem_r32(rend + 0x284u);
                cpu->r[0] = gc;
                cpu->r[1] = slot_des;
                cpu->r[2] = slot_pt;
                recomp_call(cpu, mem_r32(mem_r32(gc) + 0xA4u)); /* DrawText */

                if (scroll_off > 0) {
                    cpu->r[0] = font;
                    recomp_call(cpu, mem_r32(mem_r32(font) + 0x34u));
                    cpu->r[0] = slot_pt;
                    cpu->r[1] = (uint32_t)(draw_x + text_w + (int32_t)cpu->r[0]);
                    cpu->r[2] = (uint32_t)draw_y;
                    recomp_call(cpu, IMP_TPOINT_SETXY);

                    gc = mem_r32(rend + 0x284u);
                    cpu->r[0] = gc;
                    cpu->r[1] = slot_des;
                    cpu->r[2] = slot_pt;
                    recomp_call(cpu, mem_r32(mem_r32(gc) + 0xA4u));
                }

                if (overflow > 0) {
                    gc = mem_r32(rend + 0x284u);
                    cpu->r[0] = gc;
                    recomp_call(cpu, mem_r32(mem_r32(gc) + 0x1Cu)); /* CancelClippingRect */
                }

                gc = mem_r32(rend + 0x284u);
                cpu->r[0] = gc;
                recomp_call(cpu, mem_r32(mem_r32(gc) + 0x28u)); /* DiscardFont */
                break;
            }
            case 27: {
                uint32_t p = mem_r32(slot_ptr);
                cpu->r[0] = mem_r32(p + 0x1Cu);
                cpu->r[1] = rend;
                cpu->r[2] = p;
                recomp_call(cpu, FN_SPRITE_DRAW);
                break;
            }
            default:
                break;
        }

        pkt = mem_r32(list_ptr);
        list_ptr += 4u;
    }

    cpu->r[13] += 0x40u;

    /* Post-process fade overlay */
    cpu->r[0] = rend;
    recomp_call(cpu, FN_POST_FADE);
    return true;
}

/* =========================================================================
 * Flat Clippers (0x10078BDC, 0x100792E8)
 * ========================================================================= */

/* 0x10078BDC: Cohen-Sutherland 3D frustum line clipper (XYZ) */
bool decomp_rast_clip_line_flat(Cpu *cpu) {
    uint32_t rend = cpu->r[0];
    uint32_t v0p  = cpu->r[1];
    uint32_t v1p  = cpu->r[2];

    int32_t nx = 0, ny = 0, nz = 0;
    uint32_t accept = 0, done = 0;
    uint32_t used_planes = 0;

    while (!done) {
        uint32_t c0 = mem_r32(v0p + 0x10u);
        uint32_t c1 = mem_r32(v1p + 0x10u);
        if ((c0 | c1) == 0) {
            accept = 1;
            done = 1;
            break;
        }
        if ((c0 & c1) != 0) {
            done = 1;
            break;
        }

        uint32_t oc = (c0 != 0) ? c0 : c1;
        int32_t x0 = (int32_t)mem_r32(v0p + 0u), y0 = (int32_t)mem_r32(v0p + 4u), z0 = (int32_t)mem_r32(v0p + 8u);
        int32_t x1 = (int32_t)mem_r32(v1p + 0u), y1 = (int32_t)mem_r32(v1p + 4u), z1 = (int32_t)mem_r32(v1p + 8u);

        if (oc & 4u) {
            int32_t plane = (int32_t)mem_r32(rend + 0x150u);
            int32_t dy = y1 - y0;
            if (dy != 0) {
                int32_t t = fp18_mul(plane - y0, div_s32(0x40000000, dy));
                nx = x0 + fp12_mul(x1 - x0, t);
                nz = z0 + fp12_mul(z1 - z0, t);
            }
            ny = plane;
        } else if (oc & 8u) {
            int32_t plane = (int32_t)mem_r32(rend + 0x158u);
            if (!(used_planes & 8u)) {
                int32_t dy = y1 - y0;
                if (dy != 0) {
                    used_planes |= 8u;
                    int32_t t = fp18_mul(plane - y0, div_s32(0x40000000, dy));
                    nx = x0 + fp12_mul(x1 - x0, t);
                    nz = z0 + fp12_mul(z1 - z0, t);
                }
            }
            ny = plane;
        } else if (oc & 1u) {
            int32_t plane = (int32_t)mem_r32(rend + 0x14Cu);
            int32_t dx = x1 - x0;
            if (dx != 0) {
                int32_t t = fp18_mul(plane - x0, div_s32(0x40000000, dx));
                ny = y0 + fp12_mul(y1 - y0, t);
                nz = z0 + fp12_mul(z1 - z0, t);
            }
            nx = plane;
        } else if (oc & 2u) {
            int32_t plane = (int32_t)mem_r32(rend + 0x154u);
            int32_t dx = x1 - x0;
            if (dx != 0) {
                int32_t t = fp18_mul(plane - x0, div_s32(0x40000000, dx));
                ny = y0 + fp12_mul(y1 - y0, t);
                nz = z0 + fp12_mul(z1 - z0, t);
            }
            nx = plane;
        } else if (oc & 0x10u) {
            int32_t plane = (int32_t)mem_r32(rend + 0x15Cu);
            if (!(used_planes & 0x10u)) {
                int32_t dz = z1 - z0;
                if (dz != 0) {
                    used_planes |= 0x10u;
                    int32_t t = fp18_mul(plane - z0, div_s32(0x40000000, dz));
                    nx = x0 + fp12_mul(x1 - x0, t);
                    ny = y0 + fp12_mul(y1 - y0, t);
                }
            }
            nz = plane;
        } else if (oc & 0x20u) {
            int32_t plane = (int32_t)mem_r32(rend + 0x160u);
            if (!(used_planes & 0x20u)) {
                int32_t dz = z1 - z0;
                if (dz != 0) {
                    used_planes |= 0x20u;
                    int32_t t = fp18_mul(plane - z0, div_s32(0x40000000, dz));
                    nx = x0 + fp12_mul(x1 - x0, t);
                    ny = y0 + fp12_mul(y1 - y0, t);
                }
            }
            nz = plane;
        }

        uint32_t target = (oc == c0) ? v0p : v1p;
        mem_w32(target + 0u, (uint32_t)nx);
        mem_w32(target + 4u, (uint32_t)ny);
        mem_w32(target + 8u, (uint32_t)nz);
        mem_w32(target + 0x10u, compute_outcode_xyz(cpu, rend, nx, ny, nz));
    }

    cpu->r[0] = accept;
    return true;
}

static void clip_poly_edge_flat(Cpu *cpu, uint32_t rend, RastVert *out,
                                const RastVert *v0, const RastVert *v1, uint32_t plane) {
    int32_t nx = 0, ny = 0, nz = 0;
    switch (plane) {
        case 1u: {
            int32_t p = (int32_t)mem_r32(rend + 0x14Cu);
            int32_t dx = v1->x - v0->x;
            if (dx != 0) {
                int32_t t = fp18_mul(p - v0->x, div_s32(0x40000000, dx));
                ny = v0->y + fp12_mul(v1->y - v0->y, t);
                nz = v0->z + fp12_mul(v1->z - v0->z, t);
            }
            nx = p;
            break;
        }
        case 2u: {
            int32_t p = (int32_t)mem_r32(rend + 0x154u);
            int32_t dx = v1->x - v0->x;
            if (dx != 0) {
                int32_t t = fp18_mul(p - v0->x, div_s32(0x40000000, dx));
                ny = v0->y + fp12_mul(v1->y - v0->y, t);
                nz = v0->z + fp12_mul(v1->z - v0->z, t);
            }
            nx = p;
            break;
        }
        case 4u: {
            int32_t p = (int32_t)mem_r32(rend + 0x150u);
            int32_t dy = v1->y - v0->y;
            if (dy != 0) {
                int32_t t = fp18_mul(p - v0->y, div_s32(0x40000000, dy));
                nx = v0->x + fp12_mul(v1->x - v0->x, t);
                nz = v0->z + fp12_mul(v1->z - v0->z, t);
            }
            ny = p;
            break;
        }
        case 8u: {
            int32_t p = (int32_t)mem_r32(rend + 0x158u);
            int32_t dy = v1->y - v0->y;
            if (dy != 0) {
                int32_t t = fp18_mul(p - v0->y, div_s32(0x40000000, dy));
                nx = v0->x + fp12_mul(v1->x - v0->x, t);
                nz = v0->z + fp12_mul(v1->z - v0->z, t);
            }
            ny = p;
            break;
        }
        case 16u: {
            int32_t p = (int32_t)mem_r32(rend + 0x15Cu);
            int32_t dz = v1->z - v0->z;
            if (dz != 0) {
                int32_t t = fp18_mul(p - v0->z, div_s32(0x40000000, dz));
                nx = v0->x + fp12_mul(v1->x - v0->x, t);
                ny = v0->y + fp12_mul(v1->y - v0->y, t);
            }
            nz = p;
            break;
        }
        default:
            break;
    }
    out->x = nx;
    out->y = ny;
    out->z = nz;
    out->col = v0->col;
    out->outcode = compute_outcode_xyz(cpu, rend, nx, ny, nz);
}

/* 0x100792E8: Sutherland-Hodgman single-plane edge intersection (XYZ) */
bool decomp_rast_clip_poly_flat(Cpu *cpu) {
    uint32_t rend = cpu->r[0];
    uint32_t outp = cpu->r[1];
    uint32_t v0p  = cpu->r[2];
    uint32_t v1p  = cpu->r[3];
    uint32_t plane = mem_r32(cpu->r[13]);

    RastVert v0, v1, out;
    read_vert20(v0p, &v0);
    read_vert20(v1p, &v1);
    clip_poly_edge_flat(cpu, rend, &out, &v0, &v1, plane);
    write_vert20(outp, &out);
    return true;
}

static int clip_polygon_flat(Cpu *cpu, uint32_t rend, RastVert *verts, int n) {
    static const uint32_t planes[5] = { 0x10u, 0x01u, 0x02u, 0x04u, 0x08u };
    RastVert buf[16];
    for (int pi = 0; pi < 5; pi++) {
        uint32_t mask = planes[pi];
        int out_n = 0;
        if (n > 0) {
            const RastVert *prev = &verts[n - 1];
            for (int i = 0; i < n; i++) {
                const RastVert *curr = &verts[i];
                bool curr_out = (curr->outcode & mask) != 0;
                bool prev_out = (prev->outcode & mask) != 0;
                if (!curr_out) {
                    if (prev_out) {
                        clip_poly_edge_flat(cpu, rend, &buf[out_n++], prev, curr, mask);
                    }
                    buf[out_n++] = *curr;
                } else if (!prev_out) {
                    clip_poly_edge_flat(cpu, rend, &buf[out_n++], prev, curr, mask);
                }
                prev = curr;
            }
        }
        n = out_n;
        for (int i = 0; i < n; i++) verts[i] = buf[i];
    }
    return n;
}

/* =========================================================================
 * Flat Bresenham Line Rasterizers (0x1007989C, 0x1007B7E8)
 * ========================================================================= */

/* 0x1007989C (+ inline asm 0x100798E0): Flat Z-buffered Bresenham Line */
bool decomp_rast_line_flat_z(Cpu *cpu) {
    uint32_t rend = cpu->r[0];
    uint32_t pp   = cpu->r[1];
    uint32_t v0p  = mem_r32(pp);
    uint32_t v1p  = v0p + 0x14u;
    mem_w32(pp, v0p + 0x28u);

    if ((mem_r32(v0p + 0x10u) | mem_r32(v1p + 0x10u)) != 0) {
        cpu->r[0] = rend; cpu->r[1] = v0p; cpu->r[2] = v1p;
        decomp_rast_clip_line_flat(cpu);
        if ((cpu->r[0] & 0xFFu) == 0) return true;
    }

    uint32_t zbuf = mem_r32(rend + 0x248u);
    uint32_t fb   = mem_r32(rend + 0x274u);
    uint32_t a = v0p, b = v1p;

    int32_t dx_fp = (int32_t)mem_r32(b) - (int32_t)mem_r32(a);
    int32_t dy_fp = (int32_t)mem_r32(b + 4u) - (int32_t)mem_r32(a + 4u);
    int32_t adx_fp = iabs32(dx_fp);
    int32_t ady_fp = iabs32(dy_fp);

    if (ady_fp <= adx_fp) {
        if (dx_fp < 0) { uint32_t t = a; a = b; b = t; dy_fp = -dy_fp; }
        int32_t sx = fp12_round((int32_t)mem_r32(a));
        int32_t sy = fp12_round((int32_t)mem_r32(a + 4u));
        int32_t idx = sy * FB_STRIDE_PX + sx;
        int32_t z = (int32_t)mem_r32(a + 8u);
        uint16_t col = (uint16_t)mem_r32(a + 12u);
        uint32_t zp = zbuf + (uint32_t)idx * 4u;
        uint32_t fp = fb   + (uint32_t)idx * 2u;

        /* First pixel: original asm does strgt r0, [sl] (preserves old zbuf) */
        if ((int32_t)mem_r32(zp) > z) {
            mem_w16(fp, col);
        }

        int32_t steps = fp12_round(adx_fp);
        if (steps < 1) return true;
        int32_t dz = fp12_mul((int32_t)mem_r32(b + 8u) - z, div_s32(0x1000, steps));
        int32_t dy2 = fp12_round(ady_fp) << 1;
        int32_t err = dy2 - steps;
        int32_t err_dec = dy2 - (steps << 1);

        int32_t cnt = steps - 1;
        if (dy_fp > 0) {
            do {
                z += dz;
                if (err < 1) { err += dy2; }
                else { err += err_dec; zp += ZB_STRIDE_BYTES; fp += FB_STRIDE_BYTES; }
                zp += 4u; fp += 2u;
                if ((int32_t)mem_r32(zp) > z) { mem_w32(zp, (uint32_t)z); mem_w16(fp, col); }
            } while (--cnt >= 0);
        } else if (dy_fp < 0) {
            do {
                z += dz;
                if (err < 1) { err += dy2; }
                else { err += err_dec; zp -= ZB_STRIDE_BYTES; fp -= FB_STRIDE_BYTES; }
                zp += 4u; fp += 2u;
                if ((int32_t)mem_r32(zp) > z) { mem_w32(zp, (uint32_t)z); mem_w16(fp, col); }
            } while (--cnt >= 0);
        } else {
            do {
                z += dz;
                zp += 4u; fp += 2u;
                if ((int32_t)mem_r32(zp) > z) { mem_w32(zp, (uint32_t)z); mem_w16(fp, col); }
            } while (--cnt >= 0);
        }
    } else {
        if (dy_fp < 0) { uint32_t t = a; a = b; b = t; dx_fp = -dx_fp; }
        int32_t sx = fp12_round((int32_t)mem_r32(a));
        int32_t sy = fp12_round((int32_t)mem_r32(a + 4u));
        int32_t idx = sy * FB_STRIDE_PX + sx;
        int32_t z = (int32_t)mem_r32(a + 8u);
        uint16_t col = (uint16_t)mem_r32(a + 12u);
        uint32_t zp = zbuf + (uint32_t)idx * 4u;
        uint32_t fp = fb   + (uint32_t)idx * 2u;

        if ((int32_t)mem_r32(zp) > z) {
            mem_w16(fp, col);
        }

        int32_t steps = fp12_round(ady_fp);
        if (steps < 1) return true;
        int32_t dz = fp12_mul((int32_t)mem_r32(b + 8u) - z, div_s32(0x1000, steps));
        int32_t dx2 = fp12_round(adx_fp) << 1;
        int32_t err = dx2 - steps;
        int32_t err_dec = dx2 - (steps << 1);

        int32_t cnt = steps - 1;
        if (dx_fp > 0) {
            do {
                z += dz;
                if (err < 1) { err += dx2; }
                else { err += err_dec; zp += 4u; fp += 2u; }
                zp += ZB_STRIDE_BYTES; fp += FB_STRIDE_BYTES;
                if ((int32_t)mem_r32(zp) > z) { mem_w32(zp, (uint32_t)z); mem_w16(fp, col); }
            } while (--cnt >= 0);
        } else if (dx_fp < 0) {
            do {
                z += dz;
                if (err < 1) { err += dx2; }
                else { err += err_dec; zp -= 4u; fp -= 2u; }
                zp += ZB_STRIDE_BYTES; fp += FB_STRIDE_BYTES;
                if ((int32_t)mem_r32(zp) > z) { mem_w32(zp, (uint32_t)z); mem_w16(fp, col); }
            } while (--cnt >= 0);
        } else {
            do {
                z += dz;
                zp += ZB_STRIDE_BYTES; fp += FB_STRIDE_BYTES;
                if ((int32_t)mem_r32(zp) > z) { mem_w32(zp, (uint32_t)z); mem_w16(fp, col); }
            } while (--cnt >= 0);
        }
    }
    return true;
}

/* 0x1007B7E8 (+ inline asm 0x1007B828): Flat No-Z Bresenham Line */
bool decomp_rast_line_flat_noz(Cpu *cpu) {
    uint32_t rend = cpu->r[0];
    uint32_t pp   = cpu->r[1];
    uint32_t v0p  = mem_r32(pp);
    uint32_t v1p  = v0p + 0x14u;
    mem_w32(pp, v0p + 0x28u);

    if ((mem_r32(v0p + 0x10u) | mem_r32(v1p + 0x10u)) != 0) {
        cpu->r[0] = rend; cpu->r[1] = v0p; cpu->r[2] = v1p;
        decomp_rast_clip_line_flat(cpu);
        if ((cpu->r[0] & 0xFFu) == 0) return true;
    }

    uint32_t fb = mem_r32(rend + 0x274u);
    uint32_t a = v0p, b = v1p;

    int32_t dx_fp = (int32_t)mem_r32(b) - (int32_t)mem_r32(a);
    int32_t dy_fp = (int32_t)mem_r32(b + 4u) - (int32_t)mem_r32(a + 4u);
    int32_t adx_fp = iabs32(dx_fp);
    int32_t ady_fp = iabs32(dy_fp);

    if (ady_fp <= adx_fp) {
        if (dx_fp < 0) { uint32_t t = a; a = b; b = t; dy_fp = -dy_fp; }
        int32_t sx = fp12_round((int32_t)mem_r32(a));
        int32_t sy = fp12_round((int32_t)mem_r32(a + 4u));
        uint16_t col = (uint16_t)mem_r32(a + 12u);
        uint32_t fp = fb + (uint32_t)(sy * FB_STRIDE_PX + sx) * 2u;
        mem_w16(fp, col);

        int32_t steps = fp12_round(adx_fp);
        if (steps < 1) return true;
        int32_t dy2 = fp12_round(ady_fp) << 1;
        int32_t err = dy2 - steps;
        int32_t err_dec = dy2 - (steps << 1);
        int32_t cnt = steps - 1;

        if (dy_fp > 0) {
            do {
                if (err < 1) err += dy2;
                else { err += err_dec; fp += FB_STRIDE_BYTES; }
                fp += 2u; mem_w16(fp, col);
            } while (--cnt >= 0);
        } else if (dy_fp < 0) {
            do {
                if (err < 1) err += dy2;
                else { err += err_dec; fp -= FB_STRIDE_BYTES; }
                fp += 2u; mem_w16(fp, col);
            } while (--cnt >= 0);
        } else {
            do {
                fp += 2u; mem_w16(fp, col);
            } while (--cnt >= 0);
        }
    } else {
        if (dy_fp < 0) { uint32_t t = a; a = b; b = t; dx_fp = -dx_fp; }
        int32_t sx = fp12_round((int32_t)mem_r32(a));
        int32_t sy = fp12_round((int32_t)mem_r32(a + 4u));
        uint16_t col = (uint16_t)mem_r32(a + 12u);
        uint32_t fp = fb + (uint32_t)(sy * FB_STRIDE_PX + sx) * 2u;
        mem_w16(fp, col);

        int32_t steps = fp12_round(ady_fp);
        if (steps < 1) return true;
        int32_t dx2 = fp12_round(adx_fp) << 1;
        int32_t err = dx2 - steps;
        int32_t err_dec = dx2 - (steps << 1);
        int32_t cnt = steps - 1;

        if (dx_fp > 0) {
            do {
                if (err < 1) err += dx2;
                else { err += err_dec; fp += 2u; }
                fp += FB_STRIDE_BYTES; mem_w16(fp, col);
            } while (--cnt >= 0);
        } else if (dx_fp < 0) {
            do {
                if (err < 1) err += dx2;
                else { err += err_dec; fp -= 2u; }
                fp += FB_STRIDE_BYTES; mem_w16(fp, col);
            } while (--cnt >= 0);
        } else {
            do {
                fp += FB_STRIDE_BYTES; mem_w16(fp, col);
            } while (--cnt >= 0);
        }
    }
    return true;
}

/* =========================================================================
 * Xiaolin Wu Anti-Aliased Flat Lines (0x1007CF24, 0x1007D35C)
 * ========================================================================= */
static inline uint16_t blend_rgb444_w(uint16_t bg, uint16_t fg, uint32_t w_bg, uint32_t w_fg) {
    uint32_t r = (((bg >> 8) & 0xFu) * w_bg + ((fg >> 8) & 0xFu) * w_fg) & 0xF0u;
    uint32_t g = (((bg >> 4) & 0xFu) * w_bg + ((fg >> 4) & 0xFu) * w_fg) & 0xF0u;
    uint32_t b = ((bg & 0xFu) * w_bg + (fg & 0xFu) * w_fg) & 0xF0u;
    return (uint16_t)((r << 4) | g | (b >> 4));
}

/* 0x1007CF24 (+ inline asm 0x1007CF88): Flat Z-Biased Xiaolin Wu AA Line */
bool decomp_rast_line_flat_zbias_aa(Cpu *cpu) {
    uint32_t rend = cpu->r[0];
    uint32_t pp   = cpu->r[1];
    uint32_t v0p  = mem_r32(pp);
    uint32_t v1p  = v0p + 0x14u;
    mem_w32(pp, v0p + 0x28u);

    if ((mem_r32(v0p + 0x10u) | mem_r32(v1p + 0x10u)) != 0) {
        cpu->r[0] = rend; cpu->r[1] = v0p; cpu->r[2] = v1p;
        decomp_rast_clip_line_flat(cpu);
        if ((cpu->r[0] & 0xFFu) == 0) return true;
    }

    int32_t zbias = (int32_t)mem_r32(rend + 0x250u);
    mem_w32(v0p + 8u, (uint32_t)((int32_t)mem_r32(v0p + 8u) - zbias));
    mem_w32(v1p + 8u, (uint32_t)((int32_t)mem_r32(v1p + 8u) - zbias));

    uint32_t zbuf = mem_r32(rend + 0x248u);
    uint32_t fb   = mem_r32(rend + 0x274u);
    uint32_t a = v0p, b = v1p;

    if ((int32_t)mem_r32(a + 4u) > (int32_t)mem_r32(b + 4u)) {
        uint32_t t = a; a = b; b = t;
    }

    int32_t x0 = fp12_round((int32_t)mem_r32(a + 0u));
    int32_t x1 = fp12_round((int32_t)mem_r32(b + 0u));
    int32_t y0 = fp12_round((int32_t)mem_r32(a + 4u));
    int32_t y1 = fp12_round((int32_t)mem_r32(b + 4u));

    int32_t z1 = (int32_t)mem_r32(b + 8u);
    uint16_t col = (uint16_t)mem_r32(b + 12u);
    int32_t idx1 = y1 * FB_STRIDE_PX + x1;
    int32_t zbuf_end = (int32_t)mem_r32(zbuf + (uint32_t)idx1 * 4u);
    if (zbuf_end > z1) {
        mem_w32(zbuf + (uint32_t)idx1 * 4u, (uint32_t)z1);
        mem_w16(fb + (uint32_t)idx1 * 2u, col);
    }

    int32_t idx0 = y0 * FB_STRIDE_PX + x0;
    uint32_t zp = zbuf + (uint32_t)idx0 * 4u;
    uint32_t fp = fb   + (uint32_t)idx0 * 2u;
    int32_t z = (int32_t)mem_r32(a + 8u);
    /* Original asm compares zbuf_end (r6) against z (r8) at 0x1007d02c */
    if (zbuf_end > z) {
        mem_w32(zp, (uint32_t)z);
        mem_w16(fp, col);
    }

    int32_t dy = y1 - y0;
    int32_t dx = x1 - x0;
    int32_t xstep = (dx >= 0) ? 1 : -1;
    if (dx < 0) dx = -dx;

    if ((uint32_t)dy <= (uint32_t)dx) {
        if ((uint32_t)dx <= 1u) return true;
        if (dy == dx) {
            /* Original asm skips dz setup (uses r7 = z1!) on diagonal: 0x1007d064 -> 0x1007d1c0 */
            int32_t cnt = dx - 1;
            do {
                zp += ZB_STRIDE_BYTES + (uint32_t)(xstep * 4);
                fp += FB_STRIDE_BYTES + (uint32_t)(xstep * 2);
                int32_t cur_z = (int32_t)mem_r32(zp);
                z += z1;
                if (cur_z > z) mem_w16(fp, col);
            } while (--cnt >= 0);
            return true;
        }
        int32_t inv_dx = div_s32(0x40000000, dx);
        int32_t dz = fp30_mul(z1 - z, inv_dx);
        if (dy < 1) {
            int32_t cnt = dx - 1;
            do {
                zp += (uint32_t)(xstep * 4);
                fp += (uint32_t)(xstep * 2);
                int32_t cur_z = (int32_t)mem_r32(zp);
                z += dz;
                if (cur_z > z) mem_w16(fp, col);
            } while (--cnt >= 0);
            return true;
        }
        uint32_t err_inc = (uint32_t)inv_dx * ((uint32_t)dy << 2);
        uint32_t acc = 0;
        int32_t cnt = dx - 1;
        do {
            uint32_t prev = acc;
            acc += err_inc;
            if (acc < prev) { zp += ZB_STRIDE_BYTES; fp += FB_STRIDE_BYTES; }
            zp += (uint32_t)(xstep * 4);
            fp += (uint32_t)(xstep * 2);
            uint32_t w = acc >> 28;
            uint32_t ztest = (w & 8u) ? zp : (zp + ZB_STRIDE_BYTES);
            z += dz;
            if ((int32_t)mem_r32(ztest) > z) {
                mem_w32(ztest, (uint32_t)z);
                uint32_t iw = w ^ 0xFu;
                mem_w16(fp, blend_rgb444_w(mem_r16(fp), col, w, iw));
                mem_w16(fp + FB_STRIDE_BYTES, blend_rgb444_w(mem_r16(fp + FB_STRIDE_BYTES), col, iw, w));
            }
        } while (--cnt >= 0);
    } else {
        if ((uint32_t)dy <= 1u) return true;
        int32_t inv_dy = div_s32(0x40000000, dy);
        int32_t dz = fp30_mul(z1 - z, inv_dy);
        if (dx < 1) {
            int32_t cnt = dy - 1;
            do {
                zp += ZB_STRIDE_BYTES;
                fp += FB_STRIDE_BYTES;
                int32_t cur_z = (int32_t)mem_r32(zp);
                z += dz;
                if (cur_z > z) mem_w16(fp, col);
            } while (--cnt >= 0);
            return true;
        }
        uint32_t err_inc = (uint32_t)inv_dy * ((uint32_t)dx << 2);
        uint32_t acc = 0;
        int32_t cnt = dy - 1;
        do {
            uint32_t prev = acc;
            acc += err_inc;
            if (acc < prev) { zp += (uint32_t)(xstep * 4); fp += (uint32_t)(xstep * 2); }
            zp += ZB_STRIDE_BYTES;
            fp += FB_STRIDE_BYTES;
            uint32_t w = acc >> 28;
            uint32_t ztest = (w & 8u) ? zp : (zp + (uint32_t)(xstep * 4));
            z += dz;
            if ((int32_t)mem_r32(ztest) > z) {
                mem_w32(ztest, (uint32_t)z);
                uint32_t iw = w ^ 0xFu;
                mem_w16(fp, blend_rgb444_w(mem_r16(fp), col, w, iw));
                uint32_t fp2 = fp + (uint32_t)(xstep * 2);
                mem_w16(fp2, blend_rgb444_w(mem_r16(fp2), col, iw, w));
            }
        } while (--cnt >= 0);
    }
    return true;
}

/* 0x1007D35C (+ inline asm 0x1007D3A0): Flat No-Z Xiaolin Wu AA Line (LUT Blend) */
bool decomp_rast_line_flat_noz_aa(Cpu *cpu) {
    uint32_t rend = cpu->r[0];
    uint32_t pp   = cpu->r[1];
    uint32_t v0p  = mem_r32(pp);
    uint32_t v1p  = v0p + 0x14u;
    mem_w32(pp, v0p + 0x28u);

    if ((mem_r32(v0p + 0x10u) | mem_r32(v1p + 0x10u)) != 0) {
        cpu->r[0] = rend; cpu->r[1] = v0p; cpu->r[2] = v1p;
        decomp_rast_clip_line_flat(cpu);
        if ((cpu->r[0] & 0xFFu) == 0) return true;
    }

    uint32_t fb  = mem_r32(rend + 0x274u);
    uint32_t lut = mem_r32(rend + 0x268u);
    uint32_t a = v0p, b = v1p;

    if ((int32_t)mem_r32(a + 4u) > (int32_t)mem_r32(b + 4u)) {
        uint32_t t = a; a = b; b = t;
    }

    int32_t x0 = fp12_round((int32_t)mem_r32(a + 0u));
    int32_t x1 = fp12_round((int32_t)mem_r32(b + 0u));
    int32_t y0 = fp12_round((int32_t)mem_r32(a + 4u));
    int32_t y1 = fp12_round((int32_t)mem_r32(b + 4u));

    uint16_t col = (uint16_t)mem_r32(b + 12u);
    mem_w16(fb + (uint32_t)(y1 * FB_STRIDE_PX + x1) * 2u, col);
    uint32_t fp = fb + (uint32_t)(y0 * FB_STRIDE_PX + x0) * 2u;
    mem_w16(fp, col);

    int32_t dy = y1 - y0;
    int32_t dx = x1 - x0;
    int32_t xstep = (dx >= 0) ? 1 : -1;
    if (dx < 0) dx = -dx;

    if ((uint32_t)dy <= (uint32_t)dx) {
        if ((uint32_t)dx <= 2u) return true;
        if (dy == dx) {
            int32_t cnt = dx - 1;
            do {
                fp += FB_STRIDE_BYTES + (uint32_t)(xstep * 2);
                mem_w16(fp, col);
            } while (--cnt >= 0);
            return true;
        }
        if (dy < 1) {
            int32_t cnt = dx - 1;
            do {
                fp += (uint32_t)(xstep * 2);
                mem_w16(fp, col);
            } while (--cnt >= 0);
            return true;
        }
        uint32_t err_inc = (uint32_t)div_s32(0x40000000, dx) * ((uint32_t)dy << 2);
        uint32_t acc = 0;
        uint32_t c12 = col & 0xFFFu;
        int32_t cnt = dx - 1;
        do {
            uint32_t prev = acc;
            acc += err_inc;
            if (acc < prev) fp += FB_STRIDE_BYTES;
            fp += (uint32_t)(xstep * 2);
            uint32_t w = acc >> 28;
            uint32_t iw = w ^ 0xFu;

            uint32_t bg0 = mem_r16(fp) & 0xFFFu;
            uint16_t p0 = (uint16_t)(mem_r16(lut + ((w << 12) | bg0) * 2u) +
                                     mem_r16(lut + ((iw << 12) | c12) * 2u));
            mem_w16(fp, p0);

            uint32_t bg1 = mem_r16(fp + FB_STRIDE_BYTES) & 0xFFFu;
            uint16_t p1 = (uint16_t)(mem_r16(lut + ((iw << 12) | bg1) * 2u) +
                                     mem_r16(lut + ((w << 12) | c12) * 2u));
            mem_w16(fp + FB_STRIDE_BYTES, p1);
        } while (--cnt >= 0);
    } else {
        if ((uint32_t)dy <= 2u) return true;
        if (dx < 1) {
            int32_t cnt = dy - 1;
            do {
                fp += FB_STRIDE_BYTES;
                mem_w16(fp, col);
            } while (--cnt >= 0);
            return true;
        }
        uint32_t err_inc = (uint32_t)div_s32(0x40000000, dy) * ((uint32_t)dx << 2);
        uint32_t acc = 0;
        uint32_t c12 = col & 0xFFFu;
        int32_t cnt = dy - 1;
        do {
            uint32_t prev = acc;
            acc += err_inc;
            if (acc < prev) fp += (uint32_t)(xstep * 2);
            fp += FB_STRIDE_BYTES;
            uint32_t w = acc >> 28;
            uint32_t iw = w ^ 0xFu;

            uint32_t bg0 = mem_r16(fp) & 0xFFFu;
            uint16_t p0 = (uint16_t)(mem_r16(lut + ((w << 12) | bg0) * 2u) +
                                     mem_r16(lut + ((iw << 12) | c12) * 2u));
            mem_w16(fp, p0);

            uint32_t fp2 = fp + (uint32_t)(xstep * 2);
            uint32_t bg1 = mem_r16(fp2) & 0xFFFu;
            uint16_t p1 = (uint16_t)(mem_r16(lut + ((iw << 12) | bg1) * 2u) +
                                     mem_r16(lut + ((w << 12) | c12) * 2u));
            mem_w16(fp2, p1);
        } while (--cnt >= 0);
    }
    return true;
}

/* =========================================================================
 * Flat Edge Walkers (Z & No-Z)
 * ========================================================================= */
static void edge_walk_flat_z(uint32_t rend, const RastVert *v0, const RastVert *v1, bool is_right) {
    uint32_t tbl = mem_r32(rend + 0x238u);
    uint32_t side_off = is_right ? 0x14u : 0x00u;

    int32_t x0 = fp12_round(v0->x), y0 = fp12_round(v0->y), z0 = v0->z;
    int32_t x1 = fp12_round(v1->x), y1 = fp12_round(v1->y), z1 = v1->z;
    int32_t dx = x1 - x0, dy = y1 - y0, dz_tot = z1 - z0;
    int32_t x = x0, y = y0, z = z0;

    if (iabs32(dx) > iabs32(dy)) {
        if (dx < 0) {
            dx = x0 - x1; dy = y0 - y1; dz_tot = z0 - z1;
            x = x1; y = y1; z = z1;
        }
        uint32_t row = tbl + (uint32_t)y * EDGE_ROW_BYTES + side_off;
        int32_t y_step = EDGE_ROW_BYTES;
        if (dy < 0) { y_step = -(int32_t)EDGE_ROW_BYTES; dy = -dy; }
        int32_t dy2 = dy << 1;
        int32_t err = dy2 - dx;
        int32_t err_dec = (dy - dx) << 1;
        int32_t dz = fp12_mul(dz_tot, div_s32(0x1000, dx));

        mem_w32(row + 0u, (uint32_t)(x << 12));
        mem_w32(row + 8u, (uint32_t)z);

        for (int32_t i = dx; i != 0; i--) {
            if (err <= 0) {
                err += dy2;
            } else {
                err += err_dec;
                if (is_right) {
                    mem_w32(row + 0u, (uint32_t)(x << 12));
                    mem_w32(row + 8u, (uint32_t)z);
                    row = (uint32_t)((int32_t)row + y_step);
                } else {
                    row = (uint32_t)((int32_t)row + y_step);
                    mem_w32(row + 0u, (uint32_t)((x + 1) << 12));
                    mem_w32(row + 8u, (uint32_t)z);
                }
            }
            x++;
            z += dz;
        }
        if (is_right) {
            mem_w32(row + 0u, (uint32_t)(x << 12));
            mem_w32(row + 8u, (uint32_t)z);
        }
    } else {
        if (y > y1) {
            dx = x0 - x1; dy = y0 - y1; dz_tot = z0 - z1;
            x = x1; y = y1; z = z1;
        }
        uint32_t row = tbl + (uint32_t)y * EDGE_ROW_BYTES + side_off;
        int32_t x_step = 1;
        if (dx < 0) { x_step = -1; dx = -dx; }
        int32_t dx2 = dx << 1;
        int32_t err = dx2 - dy;
        int32_t err_dec = (dx - dy) << 1;
        int32_t dz = (dy != 0) ? fp12_mul(dz_tot, div_s32(0x1000, dy)) : 0;

        mem_w32(row + 0u, (uint32_t)(x << 12));
        mem_w32(row + 8u, (uint32_t)z);
        for (int32_t i = dy; i != 0; i--) {
            if (err <= 0) { err += dx2; }
            else { err += err_dec; x += x_step; }
            z += dz;
            row += EDGE_ROW_BYTES;
            mem_w32(row + 0u, (uint32_t)(x << 12));
            mem_w32(row + 8u, (uint32_t)z);
        }
    }
}

bool decomp_rast_edge_r_flat_z(Cpu *cpu) {
    RastVert v0, v1;
    read_vert20(cpu->r[1], &v0);
    read_vert20(cpu->r[2], &v1);
    edge_walk_flat_z(cpu->r[0], &v0, &v1, true);
    return true;
}

bool decomp_rast_edge_l_flat_z(Cpu *cpu) {
    RastVert v0, v1;
    read_vert20(cpu->r[1], &v0);
    read_vert20(cpu->r[2], &v1);
    edge_walk_flat_z(cpu->r[0], &v0, &v1, false);
    return true;
}

static void edge_walk_flat_noz(uint32_t rend, const RastVert *v0, const RastVert *v1, bool is_right) {
    uint32_t tbl = mem_r32(rend + 0x238u);
    uint32_t side_off = is_right ? 0x14u : 0x00u;

    int32_t x0 = fp12_round(v0->x), y0 = fp12_round(v0->y);
    int32_t x1 = fp12_round(v1->x), y1 = fp12_round(v1->y);
    int32_t dx = x1 - x0, dy = y1 - y0;
    int32_t x = x0, y = y0;

    if (iabs32(dx) > iabs32(dy)) {
        if (dx < 0) { dx = x0 - x1; dy = y0 - y1; x = x1; y = y1; }
        uint32_t row = tbl + (uint32_t)y * EDGE_ROW_BYTES + side_off;
        int32_t y_step = EDGE_ROW_BYTES;
        if (dy < 0) { y_step = -(int32_t)EDGE_ROW_BYTES; dy = -dy; }
        int32_t dy2 = dy << 1;
        int32_t err = dy2 - dx;
        int32_t err_dec = (dy - dx) << 1;

        mem_w32(row, (uint32_t)(x << 12));
        for (int32_t i = dx; i != 0; i--) {
            if (err <= 0) {
                err += dy2;
            } else {
                err += err_dec;
                if (is_right) {
                    mem_w32(row, (uint32_t)(x << 12));
                    row = (uint32_t)((int32_t)row + y_step);
                } else {
                    row = (uint32_t)((int32_t)row + y_step);
                    mem_w32(row, (uint32_t)((x + 1) << 12));
                }
            }
            x++;
        }
        if (is_right) mem_w32(row, (uint32_t)(x << 12));
    } else {
        if (y > y1) { dx = x0 - x1; dy = y0 - y1; x = x1; y = y1; }
        uint32_t row = tbl + (uint32_t)y * EDGE_ROW_BYTES + side_off;
        int32_t x_step = 1;
        if (dx < 0) { x_step = -1; dx = -dx; }
        int32_t dx2 = dx << 1;
        int32_t err = dx2 - dy;
        int32_t err_dec = (dx - dy) << 1;

        mem_w32(row, (uint32_t)(x << 12));
        for (int32_t i = dy; i != 0; i--) {
            if (err <= 0) err += dx2;
            else { err += err_dec; x += x_step; }
            row += EDGE_ROW_BYTES;
            mem_w32(row, (uint32_t)(x << 12));
        }
    }
}

bool decomp_rast_edge_r_flat_noz(Cpu *cpu) {
    RastVert v0, v1;
    read_vert20(cpu->r[1], &v0);
    read_vert20(cpu->r[2], &v1);
    edge_walk_flat_noz(cpu->r[0], &v0, &v1, true);
    return true;
}

bool decomp_rast_edge_l_flat_noz(Cpu *cpu) {
    RastVert v0, v1;
    read_vert20(cpu->r[1], &v0);
    read_vert20(cpu->r[2], &v1);
    edge_walk_flat_noz(cpu->r[0], &v0, &v1, false);
    return true;
}

/* =========================================================================
 * Flat Span Fillers (0x1007BE08, inline 0x1007AC04)
 * ========================================================================= */
static void fill_spans_flat_noz(uint32_t rend, uint32_t tbl) {
    uint32_t fb = mem_r32(rend + 0x274u);
    int32_t count = (int32_t)mem_r32(tbl + 0x10u);
    int32_t y     = (int32_t)mem_r32(tbl + 0x04u);
    uint16_t col  = mem_r16(tbl + 0x0Cu);

    uint32_t fp_row = fb + (uint32_t)(y * FB_STRIDE_PX) * 2u;
    uint32_t row = tbl + (uint32_t)y * EDGE_ROW_BYTES;

    do {
        int32_t x0 = (int32_t)mem_r32(row + 0x00u);
        int32_t x1 = (int32_t)mem_r32(row + 0x14u);
        int32_t dx = x1 - x0;
        if (dx >= 0) {
            int32_t n = (dx >> 12) + 1;
            uint32_t fp = fp_row + (uint32_t)(x0 >> 12) * 2u;
            for (int32_t i = 0; i < n; i++) {
                mem_w16(fp + (uint32_t)i * 2u, col);
            }
        }
        fp_row += FB_STRIDE_BYTES;
        row += EDGE_ROW_BYTES;
    } while (--count >= 0);
}

bool decomp_rast_span_flat_noz(Cpu *cpu) {
    fill_spans_flat_noz(cpu->r[0], cpu->r[1]);
    return true;
}

static void fill_spans_flat_z(uint32_t rend, uint32_t tbl) {
    uint32_t zbuf = mem_r32(rend + 0x248u);
    uint32_t fb   = mem_r32(rend + 0x274u);
    int32_t count = (int32_t)mem_r32(tbl + 0x10u);
    int32_t y     = (int32_t)mem_r32(tbl + 0x04u);
    uint16_t col  = (uint16_t)mem_r32(tbl + 0x0Cu);

    uint32_t zp_row = zbuf + (uint32_t)(y * FB_STRIDE_PX) * 4u;
    uint32_t fp_row = fb   + (uint32_t)(y * FB_STRIDE_PX) * 2u;
    uint32_t row = tbl + (uint32_t)y * EDGE_ROW_BYTES;

    do {
        int32_t x0 = (int32_t)mem_r32(row + 0x00u);
        int32_t x1 = (int32_t)mem_r32(row + 0x14u);
        int32_t dx = x1 - x0;
        if (dx >= 0) {
            int32_t sx = x0 >> 12;
            uint32_t zp = zp_row + (uint32_t)sx * 4u;
            uint32_t fp = fp_row + (uint32_t)sx * 2u;
            int32_t z  = (int32_t)mem_r32(row + 0x08u);
            int32_t z1 = (int32_t)mem_r32(row + 0x1Cu);

            /* Pixel 0: original asm does strgt r0, [sl] (preserves old zbuf) */
            if ((int32_t)mem_r32(zp) > z) {
                mem_w16(fp, col);
            }

            int32_t steps = dx >> 12;
            if (steps >= 1) {
                int32_t dz = fp12_mul(z1 - z, div_s32(0x1000, steps));
                int32_t rem = steps - 1;
                do {
                    zp += 4u;
                    z += dz;
                    fp += 2u;
                    if ((int32_t)mem_r32(zp) > z) {
                        mem_w32(zp, (uint32_t)z);
                        mem_w16(fp, col);
                    }
                } while (--rem >= 0);
            }
        }
        zp_row += ZB_STRIDE_BYTES;
        fp_row += FB_STRIDE_BYTES;
        row += EDGE_ROW_BYTES;
    } while (--count >= 0);
}

/* =========================================================================
 * Flat Polygon Rasterizers (0x1007A420, 0x1007BEB8, 0x1007C554, 0x1007CA1C)
 * ========================================================================= */
static inline int32_t tri_cross_px(const RastVert *v0, const RastVert *v1, const RastVert *v2) {
    int32_t x0 = fp12_round(v0->x), y0 = fp12_round(v0->y);
    int32_t x1 = fp12_round(v1->x), y1 = fp12_round(v1->y);
    int32_t x2 = fp12_round(v2->x), y2 = fp12_round(v2->y);
    return (y1 - y0) * (x2 - x0) - (x1 - x0) * (y2 - y0);
}

static inline void sort_tri_y(RastVert *v0, RastVert *v1, RastVert *v2) {
    if (v1->y > v2->y) { RastVert t = *v1; *v1 = *v2; *v2 = t; }
    if (v0->y > v1->y) {
        RastVert t = *v0; *v0 = *v1; *v1 = t;
        if (v1->y > v2->y) { t = *v1; *v1 = *v2; *v2 = t; }
    }
}

/* 0x1007A420 (+ inline asm 0x1007AC04): Flat Z-Buffered Triangle */
bool decomp_rast_tri_flat_z(Cpu *cpu) {
    uint32_t rend = cpu->r[0];
    uint32_t pp   = cpu->r[1];
    uint32_t vp   = mem_r32(pp);
    mem_w32(pp, vp + 0x3Cu);

    RastVert v0, v1, v2;
    read_vert20(vp + 0x00u, &v0);
    read_vert20(vp + 0x14u, &v1);
    read_vert20(vp + 0x28u, &v2);
    sort_tri_y(&v0, &v1, &v2);

    int32_t ymin = fp12_round(v0.y);
    int32_t ymax = fp12_round(v2.y);
    int16_t col  = (int16_t)(v0.col & 0xFFFFu);
    int32_t zbias = (int32_t)mem_r32(rend + 0x250u);

    if ((v0.outcode | v1.outcode | v2.outcode) != 0) {
        int32_t winding = (tri_cross_px(&v0, &v1, &v2) > 0) ? 1 : -1;
        RastVert poly[16];
        poly[0] = v0; poly[1] = v1; poly[2] = v2;
        int n = clip_polygon_flat(cpu, rend, poly, 3);
        if (n == 0) return true;

        ymin = 0xD0;
        ymax = 0;
        for (int i = 0; i < n; i++) poly[i].z -= zbias;

        for (int i = 0; i < n; i++) {
            int j = (i + 1 < n) ? (i + 1) : 0;
            const RastVert *a = &poly[i], *b = &poly[j];
            if (a->y > (ymax << 12)) ymax = fp12_round(a->y);
            if (a->y < (ymin << 12)) ymin = fp12_round(a->y);

            int32_t dy = b->y - a->y;
            if (dy == 0) continue;
            if (dy < 0) {
                const RastVert *t = a; a = b; b = t;
                if (dy <= -0xD0000) continue;
            } else {
                if (dy >= 0xD0000) continue;
            }
            int32_t side = winding * dy;
            if (side > 0) {
                edge_walk_flat_z(rend, a, b, false);
            } else if (side < 0) {
                edge_walk_flat_z(rend, a, b, true);
            } else {
                edge_walk_flat_z(rend, a, b, false);
                edge_walk_flat_z(rend, a, b, true);
            }
        }
    } else {
        v0.z -= zbias;
        v1.z -= zbias;
        v2.z -= zbias;
        int32_t y0r = fp12_round(v0.y), y1r = fp12_round(v1.y), y2r = fp12_round(v2.y);
        if (y0r == y1r) {
            if (v0.x < v1.x) {
                edge_walk_flat_z(rend, &v0, &v2, false);
                edge_walk_flat_z(rend, &v1, &v2, true);
            } else {
                edge_walk_flat_z(rend, &v0, &v2, true);
                edge_walk_flat_z(rend, &v1, &v2, false);
            }
        } else if (y1r == y2r) {
            if (v1.x < v2.x) {
                edge_walk_flat_z(rend, &v0, &v1, false);
                edge_walk_flat_z(rend, &v0, &v2, true);
            } else {
                edge_walk_flat_z(rend, &v0, &v1, true);
                edge_walk_flat_z(rend, &v0, &v2, false);
            }
        } else {
            if (tri_cross_px(&v0, &v1, &v2) < 0) {
                edge_walk_flat_z(rend, &v0, &v2, false);
                edge_walk_flat_z(rend, &v0, &v1, true);
                edge_walk_flat_z(rend, &v1, &v2, true);
            } else {
                edge_walk_flat_z(rend, &v0, &v2, true);
                edge_walk_flat_z(rend, &v0, &v1, false);
                edge_walk_flat_z(rend, &v1, &v2, false);
            }
        }
    }

    uint32_t tbl = mem_r32(rend + 0x238u);
    mem_w32(tbl + 0x04u, (uint32_t)ymin);
    mem_w32(tbl + 0x10u, (uint32_t)(ymax - ymin));
    mem_w32(tbl + 0x0Cu, (uint32_t)(int32_t)col);
    fill_spans_flat_z(rend, tbl);
    return true;
}

/* 0x1007BEB8: Flat No-Z Triangle */
bool decomp_rast_tri_flat_noz(Cpu *cpu) {
    uint32_t rend = cpu->r[0];
    uint32_t pp   = cpu->r[1];
    uint32_t vp   = mem_r32(pp);
    mem_w32(pp, vp + 0x3Cu);

    RastVert v0, v1, v2;
    read_vert20(vp + 0x00u, &v0);
    read_vert20(vp + 0x14u, &v1);
    read_vert20(vp + 0x28u, &v2);
    sort_tri_y(&v0, &v1, &v2);

    int32_t ymin = fp12_round(v0.y);
    int32_t ymax = fp12_round(v2.y);
    int16_t col  = (int16_t)(v0.col & 0xFFFFu);

    if ((v0.outcode | v1.outcode | v2.outcode) != 0) {
        int32_t winding = (tri_cross_px(&v0, &v1, &v2) > 0) ? 1 : -1;
        RastVert poly[16];
        poly[0] = v0; poly[1] = v1; poly[2] = v2;
        int n = clip_polygon_flat(cpu, rend, poly, 3);
        if (n == 0) return true;

        ymin = 0xD0;
        ymax = 0;
        for (int i = 0; i < n; i++) {
            int j = (i + 1 < n) ? (i + 1) : 0;
            const RastVert *a = &poly[i], *b = &poly[j];
            if (a->y > (ymax << 12)) ymax = fp12_round(a->y);
            if (a->y < (ymin << 12)) ymin = fp12_round(a->y);

            int32_t dy = fp12_round(b->y) - fp12_round(a->y);
            if (dy == 0) continue;
            if (dy < 0) {
                const RastVert *t = a; a = b; b = t;
                if (dy <= -0xD0) continue;
            } else {
                if (dy > 0xCF) continue;
            }
            int32_t side = winding * dy;
            if (side > 0) {
                edge_walk_flat_noz(rend, a, b, false);
            } else {
                if (side >= 0) edge_walk_flat_noz(rend, a, b, false);
                edge_walk_flat_noz(rend, a, b, true);
            }
        }
    } else {
        int32_t y0r = fp12_round(v0.y), y1r = fp12_round(v1.y), y2r = fp12_round(v2.y);
        if (y0r == y1r) {
            if (v0.x < v1.x) {
                edge_walk_flat_noz(rend, &v0, &v2, false);
                edge_walk_flat_noz(rend, &v1, &v2, true);
            } else {
                edge_walk_flat_noz(rend, &v0, &v2, true);
                edge_walk_flat_noz(rend, &v1, &v2, false);
            }
        } else if (y1r == y2r) {
            if (v1.x < v2.x) {
                edge_walk_flat_noz(rend, &v0, &v1, false);
                edge_walk_flat_noz(rend, &v0, &v2, true);
            } else {
                edge_walk_flat_noz(rend, &v0, &v1, true);
                edge_walk_flat_noz(rend, &v0, &v2, false);
            }
        } else {
            if (tri_cross_px(&v0, &v1, &v2) < 0) {
                edge_walk_flat_noz(rend, &v0, &v2, false);
                edge_walk_flat_noz(rend, &v0, &v1, true);
                edge_walk_flat_noz(rend, &v1, &v2, true);
            } else {
                edge_walk_flat_noz(rend, &v0, &v2, true);
                edge_walk_flat_noz(rend, &v0, &v1, false);
                edge_walk_flat_noz(rend, &v1, &v2, false);
            }
        }
    }

    uint32_t tbl = mem_r32(rend + 0x238u);
    mem_w32(tbl + 0x04u, (uint32_t)ymin);
    mem_w32(tbl + 0x10u, (uint32_t)(ymax - ymin));
    mem_w32(tbl + 0x0Cu, (uint32_t)(int32_t)col);
    fill_spans_flat_noz(rend, tbl);
    return true;
}

static void draw_convex_flat_noz(Cpu *cpu, uint32_t rend, uint32_t vp, int nv) {
    RastVert poly[16];
    uint32_t or_oc = 0;
    for (int i = 0; i < nv; i++) {
        read_vert20(vp + (uint32_t)i * 0x14u, &poly[i]);
        or_oc |= poly[i].outcode;
    }

    int32_t winding = (tri_cross_px(&poly[0], &poly[1], &poly[2]) > 0) ? 1 : -1;
    int n = nv;
    if (or_oc != 0) {
        n = clip_polygon_flat(cpu, rend, poly, nv);
        if (n == 0) return;
    }

    int32_t ymin = 0xD0;
    int32_t ymax = 0;
    for (int i = 0; i < n; i++) {
        int j = (i + 1 < n) ? (i + 1) : 0;
        const RastVert *a = &poly[i], *b = &poly[j];
        if (a->y > (ymax << 12)) ymax = fp12_round(a->y);
        if (a->y < (ymin << 12)) ymin = fp12_round(a->y);
        if (ymax > 0xCF || ymin < 0) return;

        int32_t dy = fp12_round(b->y) - fp12_round(a->y);
        if (dy < 0) {
            const RastVert *t = a; a = b; b = t;
            if (dy <= -0xD0) continue;
        } else {
            if (dy > 0xCF) continue;
        }
        int32_t side = winding * dy;
        if (side > 0) {
            edge_walk_flat_noz(rend, a, b, false);
        } else {
            if (side >= 0) edge_walk_flat_noz(rend, a, b, false);
            edge_walk_flat_noz(rend, a, b, true);
        }
    }

    uint32_t tbl = mem_r32(rend + 0x238u);
    mem_w32(tbl + 0x04u, (uint32_t)((ymin >= 0) ? ymin : 0));
    int32_t h = ymax - ymin;
    if (h >= 0xD0) h = 0xD0;
    mem_w32(tbl + 0x10u, (uint32_t)h);
    mem_w32(tbl + 0x0Cu, poly[0].col);
    fill_spans_flat_noz(rend, tbl);
}

/* 0x1007C554: Flat No-Z Quad */
bool decomp_rast_quad_flat_noz(Cpu *cpu) {
    uint32_t rend = cpu->r[0];
    uint32_t pp   = cpu->r[1];
    uint32_t vp   = mem_r32(pp);
    mem_w32(pp, vp + 0x50u);
    draw_convex_flat_noz(cpu, rend, vp, 4);
    return true;
}

/* 0x1007CA1C: Flat No-Z Hexagon */
bool decomp_rast_hex_flat_noz(Cpu *cpu) {
    uint32_t rend = cpu->r[0];
    uint32_t pp   = cpu->r[1];
    uint32_t vp   = mem_r32(pp);
    mem_w32(pp, vp + 0x78u);
    draw_convex_flat_noz(cpu, rend, vp, 6);
    return true;
}

/* =========================================================================
 * Gouraud & Alpha-Gouraud Color Packing Helpers
 * ========================================================================= */
static inline uint32_t pack_rgb444_fp12(int32_t r, int32_t g, int32_t b) {
    return (uint32_t)(((r >> 4) & 0xF00) | ((g >> 8) & 0xF0) | ((b >> 12) & 0xF));
}

static inline uint32_t pack_argb4444_fp12(int32_t a, int32_t r, int32_t g, int32_t b) {
    return (uint32_t)((a & 0xF000) | ((r >> 4) & 0xF00) | ((g >> 8) & 0xF0) | ((b >> 12) & 0xF));
}

static inline uint32_t pack_argb4444_fp16(int32_t a, int32_t r, int32_t g, int32_t b) {
    int32_t at = fp12_trunc(a);
    int32_t rt = fp12_trunc(r);
    int32_t gt = fp12_trunc(g);
    int32_t bt = fp12_trunc(b);
    return (uint32_t)(((at << 8) & 0xF000) | ((rt << 4) & 0xF00) | (gt & 0xF0) | ((bt >> 4) & 0xF));
}

static inline uint32_t pack_argb4444_fp16_quirk0(int32_t a, int32_t r, int32_t g, int32_t b) {
    /* Exact match for EdgeL_AlphaGour (0x10071da0..dc0) initial pixel when |dx| > |dy| */
    int32_t at = fp12_trunc(a);
    int32_t rt = fp12_trunc(r);
    int32_t gt = fp12_trunc(g);
    int32_t bt = fp12_trunc(b);
    return (uint32_t)(((at & 0xF) << 12) | ((rt & 0xF) << 8) | ((gt & 0xF) << 4) | (bt & 0xF));
}

/* =========================================================================
 * Gouraud & Alpha-Gouraud Clippers (0x10073D0C, 0x10074920, 0x10070EE0)
 * ========================================================================= */

/* 0x10073D0C: Cohen-Sutherland 3D frustum line clipper (XYZ + RGB444) */
bool decomp_rast_clip_line_gour(Cpu *cpu) {
    uint32_t rend = cpu->r[0];
    uint32_t v0p  = cpu->r[1];
    uint32_t v1p  = cpu->r[2];

    uint32_t col0 = mem_r32(v0p + 12u);
    uint32_t col1 = mem_r32(v1p + 12u);
    int32_t r0 = (int32_t)((col0 & 0xF00u) << 4);
    int32_t g0 = (int32_t)((col0 & 0x0F0u) << 8);
    int32_t b0 = (int32_t)((col0 & 0x00Fu) << 12);
    int32_t r1 = (int32_t)((col1 & 0xF00u) << 4);
    int32_t g1 = (int32_t)((col1 & 0x0F0u) << 8);
    int32_t b1 = (int32_t)((col1 & 0x00Fu) << 12);

    int32_t nx = 0, ny = 0, nz = 0, nr = 0, ng = 0, nb = 0;
    uint32_t accept = 0, done = 0;
    uint32_t z_done = 0;

    while (!done) {
        uint32_t c0 = mem_r32(v0p + 0x10u);
        uint32_t c1 = mem_r32(v1p + 0x10u);
        if ((c0 | c1) == 0) {
            accept = 1;
            done = 1;
            break;
        }
        if ((c0 & c1) != 0) {
            done = 1;
            break;
        }

        uint32_t oc = (c0 != 0) ? c0 : c1;
        int32_t x0 = (int32_t)mem_r32(v0p + 0u), y0 = (int32_t)mem_r32(v0p + 4u), z0 = (int32_t)mem_r32(v0p + 8u);
        int32_t x1 = (int32_t)mem_r32(v1p + 0u), y1 = (int32_t)mem_r32(v1p + 4u), z1 = (int32_t)mem_r32(v1p + 8u);

        if (oc & 4u) {
            int32_t plane = (int32_t)mem_r32(rend + 0x150u);
            int32_t dy = y1 - y0;
            if (dy != 0) {
                int32_t t = fp18_mul(plane - y0, div_s32(0x40000000, dy));
                nx = x0 + fp12_mul(x1 - x0, t);
                nz = z0 + fp12_mul(z1 - z0, t);
                nr = r0 + fp12_mul(r1 - r0, t);
                ng = g0 + fp12_mul(g1 - g0, t);
                nb = b0 + fp12_mul(b1 - b0, t);
            }
            ny = plane;
        } else if (oc & 8u) {
            int32_t plane = (int32_t)mem_r32(rend + 0x158u);
            int32_t dy = y1 - y0;
            if (dy != 0) {
                int32_t t = fp18_mul(plane - y0, div_s32(0x40000000, dy));
                nx = x0 + fp12_mul(x1 - x0, t);
                nz = z0 + fp12_mul(z1 - z0, t);
                nr = r0 + fp12_mul(r1 - r0, t);
                ng = g0 + fp12_mul(g1 - g0, t);
                nb = b0 + fp12_mul(b1 - b0, t);
            }
            ny = plane;
        } else if (oc & 1u) {
            int32_t plane = (int32_t)mem_r32(rend + 0x14Cu);
            int32_t dx = x1 - x0;
            if (dx != 0) {
                int32_t t = fp18_mul(plane - x0, div_s32(0x40000000, dx));
                ny = y0 + fp12_mul(y1 - y0, t);
                nz = z0 + fp12_mul(z1 - z0, t);
                nr = r0 + fp12_mul(r1 - r0, t);
                ng = g0 + fp12_mul(g1 - g0, t);
                nb = b0 + fp12_mul(b1 - b0, t);
            }
            nx = plane;
        } else if (oc & 2u) {
            int32_t plane = (int32_t)mem_r32(rend + 0x154u);
            int32_t dx = x1 - x0;
            if (dx != 0) {
                int32_t t = fp18_mul(plane - x0, div_s32(0x40000000, dx));
                ny = y0 + fp12_mul(y1 - y0, t);
                nz = z0 + fp12_mul(z1 - z0, t);
                nr = r0 + fp12_mul(r1 - r0, t);
                ng = g0 + fp12_mul(g1 - g0, t);
                nb = b0 + fp12_mul(b1 - b0, t);
            }
            nx = plane;
        } else if (oc & 0x10u) {
            int32_t plane = (int32_t)mem_r32(rend + 0x15Cu);
            int32_t dz = z1 - z0;
            if (dz != 0 && !z_done) {
                int32_t t = fp18_mul(plane - z0, div_s32(0x40000000, dz));
                nx = x0 + fp12_mul(x1 - x0, t);
                ny = y0 + fp12_mul(y1 - y0, t);
                nr = r0 + fp12_mul(r1 - r0, t);
                ng = g0 + fp12_mul(g1 - g0, t);
                nb = b0 + fp12_mul(b1 - b0, t);
            }
            z_done = 1;
            nz = plane;
        } else if (oc & 0x20u) {
            int32_t plane = (int32_t)mem_r32(rend + 0x160u);
            int32_t dz = z1 - z0;
            if (dz != 0 && !z_done) {
                int32_t t = fp18_mul(plane - z0, div_s32(0x40000000, dz));
                nx = x0 + fp12_mul(x1 - x0, t);
                ny = y0 + fp12_mul(y1 - y0, t);
                nr = r0 + fp12_mul(r1 - r0, t);
                ng = g0 + fp12_mul(g1 - g0, t);
                nb = b0 + fp12_mul(b1 - b0, t);
            }
            z_done = 1;
            nz = plane;
        }

        if (oc == c0) {
            mem_w32(v0p + 0u, (uint32_t)nx);
            mem_w32(v0p + 4u, (uint32_t)ny);
            mem_w32(v0p + 8u, (uint32_t)nz);
            r0 = nr; g0 = ng; b0 = nb;
            mem_w32(v0p + 0x10u, compute_outcode_xyz(cpu, rend, nx, ny, nz));
        } else {
            mem_w32(v1p + 0u, (uint32_t)nx);
            mem_w32(v1p + 4u, (uint32_t)ny);
            mem_w32(v1p + 8u, (uint32_t)nz);
            r1 = nr; g1 = ng; b1 = nb;
            mem_w32(v1p + 0x10u, compute_outcode_xyz(cpu, rend, nx, ny, nz));
        }
    }

    mem_w32(v0p + 12u, pack_rgb444_fp12(r0, g0, b0));
    mem_w32(v1p + 12u, pack_rgb444_fp12(r1, g1, b1));
    cpu->r[0] = accept;
    return true;
}

static void clip_poly_edge_gour(Cpu *cpu, uint32_t rend, RastVert *out,
                                const RastVert *v0, const RastVert *v1,
                                uint32_t plane, bool with_alpha) {
    int32_t r0 = (int32_t)((v0->col & 0xF00u) << 4);
    int32_t g0 = (int32_t)((v0->col & 0x0F0u) << 8);
    int32_t b0 = (int32_t)((v0->col & 0x00Fu) << 12);
    int32_t a0 = (int32_t)(v0->col & 0xF000u);
    int32_t r1 = (int32_t)((v1->col & 0xF00u) << 4);
    int32_t g1 = (int32_t)((v1->col & 0x0F0u) << 8);
    int32_t b1 = (int32_t)((v1->col & 0x00Fu) << 12);
    int32_t a1 = (int32_t)(v1->col & 0xF000u);

    int32_t nx = 0, ny = 0, nz = 0;
    int32_t nr = 0, ng = 0, nb = 0, na = 0;

    switch (plane) {
        case 1u: {
            int32_t p = (int32_t)mem_r32(rend + 0x14Cu);
            int32_t dx = v1->x - v0->x;
            if (dx != 0) {
                int32_t t = fp18_mul(p - v0->x, div_s32(0x40000000, dx));
                ny = v0->y + fp12_mul(v1->y - v0->y, t);
                nz = v0->z + fp12_mul(v1->z - v0->z, t);
                nr = r0 + fp12_mul(r1 - r0, t);
                ng = g0 + fp12_mul(g1 - g0, t);
                nb = b0 + fp12_mul(b1 - b0, t);
                if (with_alpha) na = a0 + fp12_mul(a1 - a0, t);
            }
            nx = p;
            break;
        }
        case 2u: {
            int32_t p = (int32_t)mem_r32(rend + 0x154u);
            int32_t dx = v1->x - v0->x;
            if (dx != 0) {
                int32_t t = fp18_mul(p - v0->x, div_s32(0x40000000, dx));
                ny = v0->y + fp12_mul(v1->y - v0->y, t);
                nz = v0->z + fp12_mul(v1->z - v0->z, t);
                nr = r0 + fp12_mul(r1 - r0, t);
                ng = g0 + fp12_mul(g1 - g0, t);
                nb = b0 + fp12_mul(b1 - b0, t);
                if (with_alpha) na = a0 + fp12_mul(a1 - a0, t);
            }
            nx = p;
            break;
        }
        case 4u: {
            int32_t p = (int32_t)mem_r32(rend + 0x150u);
            int32_t dy = v1->y - v0->y;
            if (dy != 0) {
                int32_t t = fp18_mul(p - v0->y, div_s32(0x40000000, dy));
                nx = v0->x + fp12_mul(v1->x - v0->x, t);
                nz = v0->z + fp12_mul(v1->z - v0->z, t);
                nr = r0 + fp12_mul(r1 - r0, t);
                ng = g0 + fp12_mul(g1 - g0, t);
                nb = b0 + fp12_mul(b1 - b0, t);
                if (with_alpha) na = a0 + fp12_mul(a1 - a0, t);
            }
            ny = p;
            break;
        }
        case 8u: {
            int32_t p = (int32_t)mem_r32(rend + 0x158u);
            int32_t dy = v1->y - v0->y;
            if (dy != 0) {
                int32_t t = fp18_mul(p - v0->y, div_s32(0x40000000, dy));
                nx = v0->x + fp12_mul(v1->x - v0->x, t);
                nz = v0->z + fp12_mul(v1->z - v0->z, t);
                nr = r0 + fp12_mul(r1 - r0, t);
                ng = g0 + fp12_mul(g1 - g0, t);
                nb = b0 + fp12_mul(b1 - b0, t);
                if (with_alpha) na = a0 + fp12_mul(a1 - a0, t);
            }
            ny = p;
            break;
        }
        case 16u: {
            int32_t p = (int32_t)mem_r32(rend + 0x15Cu);
            int32_t dz = v1->z - v0->z;
            if (dz != 0) {
                int32_t t = fp18_mul(p - v0->z, div_s32(0x40000000, dz));
                nx = v0->x + fp12_mul(v1->x - v0->x, t);
                ny = v0->y + fp12_mul(v1->y - v0->y, t);
                nr = r0 + fp12_mul(r1 - r0, t);
                ng = g0 + fp12_mul(g1 - g0, t);
                nb = b0 + fp12_mul(b1 - b0, t);
                if (with_alpha) na = a0 + fp12_mul(a1 - a0, t);
            }
            nz = p;
            break;
        }
        default:
            break;
    }

    out->x = nx;
    out->y = ny;
    out->z = nz;
    out->col = with_alpha ? pack_argb4444_fp12(na, nr, ng, nb) : pack_rgb444_fp12(nr, ng, nb);
    out->outcode = compute_outcode_xyz(cpu, rend, nx, ny, nz);
}

/* 0x10074920: Sutherland-Hodgman single-plane edge intersection (XYZ + RGB444) */
bool decomp_rast_clip_poly_gour(Cpu *cpu) {
    uint32_t rend = cpu->r[0];
    uint32_t outp = cpu->r[1];
    uint32_t v0p  = cpu->r[2];
    uint32_t v1p  = cpu->r[3];
    uint32_t plane = mem_r32(cpu->r[13]);

    RastVert v0, v1, out;
    read_vert20(v0p, &v0);
    read_vert20(v1p, &v1);
    clip_poly_edge_gour(cpu, rend, &out, &v0, &v1, plane, false);
    write_vert20(outp, &out);
    return true;
}

/* 0x10070EE0: Sutherland-Hodgman single-plane edge intersection (XYZ + ARGB4444) */
bool decomp_rast_clip_poly_alpha_gour(Cpu *cpu) {
    uint32_t rend = cpu->r[0];
    uint32_t outp = cpu->r[1];
    uint32_t v0p  = cpu->r[2];
    uint32_t v1p  = cpu->r[3];
    uint32_t plane = mem_r32(cpu->r[13]);

    RastVert v0, v1, out;
    read_vert20(v0p, &v0);
    read_vert20(v1p, &v1);
    clip_poly_edge_gour(cpu, rend, &out, &v0, &v1, plane, true);
    write_vert20(outp, &out);
    return true;
}

static int clip_polygon_gour(Cpu *cpu, uint32_t rend, RastVert *verts, int n, bool with_alpha) {
    static const uint32_t planes[5] = { 0x10u, 0x01u, 0x02u, 0x04u, 0x08u };
    RastVert buf[16];
    for (int pi = 0; pi < 5; pi++) {
        uint32_t mask = planes[pi];
        int out_n = 0;
        if (n > 0) {
            const RastVert *prev = &verts[n - 1];
            for (int i = 0; i < n; i++) {
                const RastVert *curr = &verts[i];
                bool curr_out = (curr->outcode & mask) != 0;
                bool prev_out = (prev->outcode & mask) != 0;
                if (!curr_out) {
                    if (prev_out) {
                        clip_poly_edge_gour(cpu, rend, &buf[out_n++], prev, curr, mask, with_alpha);
                    }
                    buf[out_n++] = *curr;
                } else if (!prev_out) {
                    clip_poly_edge_gour(cpu, rend, &buf[out_n++], prev, curr, mask, with_alpha);
                }
                prev = curr;
            }
        }
        n = out_n;
        for (int i = 0; i < n; i++) verts[i] = buf[i];
    }
    return n;
}

/* =========================================================================
 * Gouraud Bresenham Line Rasterizers (0x100752F4, 0x100771D8)
 * ========================================================================= */
static inline uint16_t pack_gour_line_px(int32_t r, int32_t g, int32_t b) {
    return (uint16_t)((((r >> 12) & 0xF) << 8) | (((g >> 12) & 0xF) << 4) | ((b >> 12) & 0xF));
}

/* 0x100752F4 (+ inline asm 0x10075338): Gouraud Z-Buffered Bresenham Line */
bool decomp_rast_line_gour_z(Cpu *cpu) {
    uint32_t rend = cpu->r[0];
    uint32_t pp   = cpu->r[1];
    uint32_t v0p  = mem_r32(pp);
    uint32_t v1p  = v0p + 0x14u;
    mem_w32(pp, v0p + 0x28u);

    if ((mem_r32(v0p + 0x10u) | mem_r32(v1p + 0x10u)) != 0) {
        cpu->r[0] = rend; cpu->r[1] = v0p; cpu->r[2] = v1p;
        decomp_rast_clip_line_gour(cpu);
        if ((cpu->r[0] & 0xFFu) == 0) return true;
    }

    uint32_t zbuf = mem_r32(rend + 0x248u);
    uint32_t fb   = mem_r32(rend + 0x274u);
    uint32_t a = v0p, b = v1p;

    int32_t dx_fp = (int32_t)mem_r32(b) - (int32_t)mem_r32(a);
    int32_t dy_fp = (int32_t)mem_r32(b + 4u) - (int32_t)mem_r32(a + 4u);
    int32_t adx_fp = iabs32(dx_fp);
    int32_t ady_fp = iabs32(dy_fp);

    if (ady_fp <= adx_fp) {
        if (dx_fp < 0) { uint32_t t = a; a = b; b = t; dy_fp = -dy_fp; }
        int32_t sx = fp12_round((int32_t)mem_r32(a));
        int32_t sy = fp12_round((int32_t)mem_r32(a + 4u));
        int32_t idx = sy * FB_STRIDE_PX + sx;
        int32_t z = (int32_t)mem_r32(a + 8u);
        int32_t c0 = (int32_t)mem_r32(a + 12u);
        uint32_t zp = zbuf + (uint32_t)idx * 4u;
        uint32_t fp = fb   + (uint32_t)idx * 2u;

        if ((int32_t)mem_r32(zp) > z) {
            mem_w16(fp, (uint16_t)c0);
        }

        int32_t steps = fp12_round(adx_fp);
        if (steps < 1) return true;
        int32_t c1 = (int32_t)mem_r32(b + 12u);
        int32_t inv = div_s32(0x1000, steps);
        int32_t dz = fp12_mul((int32_t)mem_r32(b + 8u) - z, inv);
        int32_t r0n = (c0 >> 8) & 0xF, g0n = (c0 >> 4) & 0xF, b0n = c0 & 0xF;
        int32_t dr = (((c1 >> 8) & 0xF) - r0n) * inv;
        int32_t dg = (((c1 >> 4) & 0xF) - g0n) * inv;
        int32_t db = ((c1 & 0xF) - b0n) * inv;
        int32_t r = r0n << 12, g = g0n << 12, bl = b0n << 12;

        int32_t dy2 = fp12_round(ady_fp) << 1;
        int32_t err = dy2 - steps;
        int32_t err_dec = dy2 - (steps << 1);
        int32_t cnt = steps - 1;

        if (dy_fp > 0) {
            do {
                r += dr; g += dg; bl += db; z += dz;
                if (err < 1) err += dy2;
                else { err += err_dec; zp += ZB_STRIDE_BYTES; fp += FB_STRIDE_BYTES; }
                zp += 4u; fp += 2u;
                if ((int32_t)mem_r32(zp) > z) {
                    mem_w32(zp, (uint32_t)z);
                    mem_w16(fp, pack_gour_line_px(r, g, bl));
                }
            } while (--cnt >= 0);
        } else if (dy_fp < 0) {
            do {
                r += dr; g += dg; bl += db; z += dz;
                if (err < 1) err += dy2;
                else { err += err_dec; zp -= ZB_STRIDE_BYTES; fp -= FB_STRIDE_BYTES; }
                zp += 4u; fp += 2u;
                if ((int32_t)mem_r32(zp) > z) {
                    mem_w32(zp, (uint32_t)z);
                    mem_w16(fp, pack_gour_line_px(r, g, bl));
                }
            } while (--cnt >= 0);
        } else {
            do {
                r += dr; g += dg; bl += db; z += dz;
                zp += 4u; fp += 2u;
                if ((int32_t)mem_r32(zp) > z) {
                    mem_w32(zp, (uint32_t)z);
                    mem_w16(fp, pack_gour_line_px(r, g, bl));
                }
            } while (--cnt >= 0);
        }
    } else {
        if (dy_fp < 0) { uint32_t t = a; a = b; b = t; dx_fp = -dx_fp; }
        int32_t sx = fp12_round((int32_t)mem_r32(a));
        int32_t sy = fp12_round((int32_t)mem_r32(a + 4u));
        int32_t idx = sy * FB_STRIDE_PX + sx;
        int32_t z = (int32_t)mem_r32(a + 8u);
        int32_t c0 = (int32_t)mem_r32(a + 12u);
        uint32_t zp = zbuf + (uint32_t)idx * 4u;
        uint32_t fp = fb   + (uint32_t)idx * 2u;

        if ((int32_t)mem_r32(zp) > z) {
            mem_w16(fp, (uint16_t)c0);
        }

        int32_t steps = fp12_round(ady_fp);
        if (steps < 1) return true;
        int32_t c1 = (int32_t)mem_r32(b + 12u);
        int32_t inv = div_s32(0x1000, steps);
        int32_t dz = fp12_mul((int32_t)mem_r32(b + 8u) - z, inv);
        int32_t r0n = (c0 >> 8) & 0xF, g0n = (c0 >> 4) & 0xF, b0n = c0 & 0xF;
        int32_t dr = (((c1 >> 8) & 0xF) - r0n) * inv;
        int32_t dg = (((c1 >> 4) & 0xF) - g0n) * inv;
        int32_t db = ((c1 & 0xF) - b0n) * inv;
        int32_t r = r0n << 12, g = g0n << 12, bl = b0n << 12;

        int32_t dx2 = fp12_round(adx_fp) << 1;
        int32_t err = dx2 - steps;
        int32_t err_dec = dx2 - (steps << 1);
        int32_t cnt = steps - 1;

        if (dx_fp > 0) {
            do {
                r += dr; g += dg; bl += db; z += dz;
                if (err < 1) err += dx2;
                else { err += err_dec; zp += 4u; fp += 2u; }
                zp += ZB_STRIDE_BYTES; fp += FB_STRIDE_BYTES;
                if ((int32_t)mem_r32(zp) > z) {
                    mem_w32(zp, (uint32_t)z);
                    mem_w16(fp, pack_gour_line_px(r, g, bl));
                }
            } while (--cnt >= 0);
        } else if (dx_fp < 0) {
            do {
                r += dr; g += dg; bl += db; z += dz;
                if (err < 1) err += dx2;
                else { err += err_dec; zp -= 4u; fp -= 2u; }
                zp += ZB_STRIDE_BYTES; fp += FB_STRIDE_BYTES;
                if ((int32_t)mem_r32(zp) > z) {
                    mem_w32(zp, (uint32_t)z);
                    mem_w16(fp, pack_gour_line_px(r, g, bl));
                }
            } while (--cnt >= 0);
        } else {
            do {
                r += dr; g += dg; bl += db; z += dz;
                zp += ZB_STRIDE_BYTES; fp += FB_STRIDE_BYTES;
                if ((int32_t)mem_r32(zp) > z) {
                    mem_w32(zp, (uint32_t)z);
                    mem_w16(fp, pack_gour_line_px(r, g, bl));
                }
            } while (--cnt >= 0);
        }
    }
    return true;
}

/* 0x100771D8 (+ inline asm 0x10077218): Gouraud No-Z Bresenham Line */
bool decomp_rast_line_gour_noz(Cpu *cpu) {
    uint32_t rend = cpu->r[0];
    uint32_t pp   = cpu->r[1];
    uint32_t v0p  = mem_r32(pp);
    uint32_t v1p  = v0p + 0x14u;
    mem_w32(pp, v0p + 0x28u);

    if ((mem_r32(v0p + 0x10u) | mem_r32(v1p + 0x10u)) != 0) {
        cpu->r[0] = rend; cpu->r[1] = v0p; cpu->r[2] = v1p;
        decomp_rast_clip_line_gour(cpu);
        if ((cpu->r[0] & 0xFFu) == 0) return true;
    }

    uint32_t fb = mem_r32(rend + 0x274u);
    uint32_t a = v0p, b = v1p;

    int32_t dx_fp = (int32_t)mem_r32(b) - (int32_t)mem_r32(a);
    int32_t dy_fp = (int32_t)mem_r32(b + 4u) - (int32_t)mem_r32(a + 4u);
    int32_t adx_fp = iabs32(dx_fp);
    int32_t ady_fp = iabs32(dy_fp);

    if (ady_fp <= adx_fp) {
        if (dx_fp < 0) { uint32_t t = a; a = b; b = t; dy_fp = -dy_fp; }
        int32_t sx = fp12_round((int32_t)mem_r32(a));
        int32_t sy = fp12_round((int32_t)mem_r32(a + 4u));
        int32_t c0 = (int32_t)mem_r32(a + 12u);
        uint32_t fp = fb + (uint32_t)(sy * FB_STRIDE_PX + sx) * 2u;
        mem_w16(fp, (uint16_t)c0);

        int32_t steps = fp12_round(adx_fp);
        if (steps < 1) return true;
        int32_t c1 = (int32_t)mem_r32(b + 12u);
        int32_t inv = div_s32(0x1000, steps);
        int32_t r0n = (c0 >> 8) & 0xF, g0n = (c0 >> 4) & 0xF, b0n = c0 & 0xF;
        int32_t dr = (((c1 >> 8) & 0xF) - r0n) * inv;
        int32_t dg = (((c1 >> 4) & 0xF) - g0n) * inv;
        int32_t db = ((c1 & 0xF) - b0n) * inv;
        int32_t r = r0n << 12, g = g0n << 12, bl = b0n << 12;

        int32_t dy2 = fp12_round(ady_fp) << 1;
        int32_t err = dy2 - steps;
        int32_t err_dec = dy2 - (steps << 1);
        int32_t cnt = steps - 1;

        if (dy_fp > 0) {
            do {
                r += dr; g += dg; bl += db;
                if (err < 1) err += dy2;
                else { err += err_dec; fp += FB_STRIDE_BYTES; }
                fp += 2u; mem_w16(fp, pack_gour_line_px(r, g, bl));
            } while (--cnt >= 0);
        } else if (dy_fp < 0) {
            do {
                r += dr; g += dg; bl += db;
                if (err < 1) err += dy2;
                else { err += err_dec; fp -= FB_STRIDE_BYTES; }
                fp += 2u; mem_w16(fp, pack_gour_line_px(r, g, bl));
            } while (--cnt >= 0);
        } else {
            do {
                r += dr; g += dg; bl += db;
                fp += 2u; mem_w16(fp, pack_gour_line_px(r, g, bl));
            } while (--cnt >= 0);
        }
    } else {
        if (dy_fp < 0) { uint32_t t = a; a = b; b = t; dx_fp = -dx_fp; }
        int32_t sx = fp12_round((int32_t)mem_r32(a));
        int32_t sy = fp12_round((int32_t)mem_r32(a + 4u));
        int32_t c0 = (int32_t)mem_r32(a + 12u);
        uint32_t fp = fb + (uint32_t)(sy * FB_STRIDE_PX + sx) * 2u;
        mem_w16(fp, (uint16_t)c0);

        int32_t steps = fp12_round(ady_fp);
        if (steps < 1) return true;
        int32_t c1 = (int32_t)mem_r32(b + 12u);
        int32_t inv = div_s32(0x1000, steps);
        int32_t r0n = (c0 >> 8) & 0xF, g0n = (c0 >> 4) & 0xF, b0n = c0 & 0xF;
        int32_t dr = (((c1 >> 8) & 0xF) - r0n) * inv;
        int32_t dg = (((c1 >> 4) & 0xF) - g0n) * inv;
        int32_t db = ((c1 & 0xF) - b0n) * inv;
        int32_t r = r0n << 12, g = g0n << 12, bl = b0n << 12;

        int32_t dx2 = fp12_round(adx_fp) << 1;
        int32_t err = dx2 - steps;
        int32_t err_dec = dx2 - (steps << 1);
        int32_t cnt = steps - 1;

        if (dx_fp > 0) {
            do {
                r += dr; g += dg; bl += db;
                if (err < 1) err += dx2;
                else { err += err_dec; fp += 2u; }
                fp += FB_STRIDE_BYTES; mem_w16(fp, pack_gour_line_px(r, g, bl));
            } while (--cnt >= 0);
        } else if (dx_fp < 0) {
            do {
                r += dr; g += dg; bl += db;
                if (err < 1) err += dx2;
                else { err += err_dec; fp -= 2u; }
                fp += FB_STRIDE_BYTES; mem_w16(fp, pack_gour_line_px(r, g, bl));
            } while (--cnt >= 0);
        } else {
            do {
                r += dr; g += dg; bl += db;
                fp += FB_STRIDE_BYTES; mem_w16(fp, pack_gour_line_px(r, g, bl));
            } while (--cnt >= 0);
        }
    }
    return true;
}

/* =========================================================================
 * Gouraud & Alpha-Gouraud Edge Walkers
 * ========================================================================= */
static void edge_walk_gour(uint32_t rend, const RastVert *v0, const RastVert *v1,
                           bool is_right, bool with_z) {
    uint32_t tbl = mem_r32(rend + 0x238u);
    uint32_t side_off = is_right ? 0x14u : 0x00u;

    int32_t x0 = fp12_round(v0->x), y0 = fp12_round(v0->y), z0 = v0->z;
    int32_t x1 = fp12_round(v1->x), y1 = fp12_round(v1->y), z1 = v1->z;
    uint32_t c0 = v0->col, c1 = v1->col;

    int32_t dx = x1 - x0, dy = y1 - y0, dz_tot = z1 - z0;
    int32_t x = x0, y = y0, z = z0;

    if (iabs32(dx) > iabs32(dy)) {
        if (dx < 0) {
            dx = x0 - x1; dy = y0 - y1; dz_tot = z0 - z1;
            x = x1; y = y1; z = z1;
            uint32_t tc = c0; c0 = c1; c1 = tc;
        }
        uint32_t row = tbl + (uint32_t)y * EDGE_ROW_BYTES + side_off;
        int32_t y_step = EDGE_ROW_BYTES;
        if (dy < 0) { y_step = -(int32_t)EDGE_ROW_BYTES; dy = -dy; }
        int32_t dy2 = dy << 1;
        int32_t err = dy2 - dx;
        int32_t err_dec = (dy - dx) << 1;
        int32_t inv = div_s32(0x1000, dx);
        int32_t dz = with_z ? fp12_mul(dz_tot, inv) : 0;
        int32_t dr = fp12_mul((((int32_t)(c1 & 0xF00u) >> 8) - ((int32_t)(c0 & 0xF00u) >> 8)) << 12, inv);
        int32_t dg = fp12_mul((((int32_t)(c1 & 0x0F0u) >> 4) - ((int32_t)(c0 & 0x0F0u) >> 4)) << 12, inv);
        int32_t db = fp12_mul((((int32_t)(c1 & 0x00Fu))      - ((int32_t)(c0 & 0x00Fu)))      << 12, inv);
        int32_t r = (int32_t)((c0 & 0xF00u) << 4);
        int32_t g = (int32_t)((c0 & 0x0F0u) << 8);
        int32_t b = (int32_t)((c0 & 0x00Fu) << 12);

        mem_w32(row + 0u, (uint32_t)(x << 12));
        if (with_z) mem_w32(row + 8u, (uint32_t)z);
        mem_w32(row + 12u, pack_rgb444_fp12(r, g, b));

        for (int32_t i = dx; i != 0; i--) {
            if (err <= 0) {
                err += dy2;
            } else {
                err += err_dec;
                if (is_right) {
                    mem_w32(row + 0u, (uint32_t)(x << 12));
                    if (with_z) mem_w32(row + 8u, (uint32_t)z);
                    mem_w32(row + 12u, pack_rgb444_fp12(r, g, b));
                    row = (uint32_t)((int32_t)row + y_step);
                } else {
                    row = (uint32_t)((int32_t)row + y_step);
                    mem_w32(row + 0u, (uint32_t)((x + 1) << 12));
                    if (with_z) mem_w32(row + 8u, (uint32_t)z);
                    mem_w32(row + 12u, pack_rgb444_fp12(r, g, b));
                }
            }
            x++;
            if (with_z) z += dz;
            r += dr; g += dg; b += db;
        }
        if (is_right) {
            mem_w32(row + 0u, (uint32_t)(x << 12));
            if (with_z) mem_w32(row + 8u, (uint32_t)z);
            mem_w32(row + 12u, pack_rgb444_fp12(r, g, b));
        }
    } else {
        if (y > y1) {
            dx = x0 - x1; dy = y0 - y1; dz_tot = z0 - z1;
            x = x1; y = y1; z = z1;
            uint32_t tc = c0; c0 = c1; c1 = tc;
        }
        uint32_t row = tbl + (uint32_t)y * EDGE_ROW_BYTES + side_off;
        int32_t x_step = 1;
        if (dx < 0) { x_step = -1; dx = -dx; }
        int32_t dx2 = dx << 1;
        int32_t err = dx2 - dy;
        int32_t err_dec = (dx - dy) << 1;
        int32_t dz = 0, dr = 0, dg = 0, db = 0;
        if (dy != 0) {
            int32_t inv = div_s32(0x1000, dy);
            if (with_z) dz = fp12_mul(dz_tot, inv);
            dr = fp12_mul((((int32_t)(c1 & 0xF00u) >> 8) - ((int32_t)(c0 & 0xF00u) >> 8)) << 12, inv);
            dg = fp12_mul((((int32_t)(c1 & 0x0F0u) >> 4) - ((int32_t)(c0 & 0x0F0u) >> 4)) << 12, inv);
            db = fp12_mul((((int32_t)(c1 & 0x00Fu))      - ((int32_t)(c0 & 0x00Fu)))      << 12, inv);
        }
        int32_t r = (int32_t)((c0 & 0xF00u) << 4);
        int32_t g = (int32_t)((c0 & 0x0F0u) << 8);
        int32_t b = (int32_t)((c0 & 0x00Fu) << 12);

        mem_w32(row + 0u, (uint32_t)(x << 12));
        if (with_z) mem_w32(row + 8u, (uint32_t)z);
        mem_w32(row + 12u, pack_rgb444_fp12(r, g, b));

        for (int32_t i = dy; i != 0; i--) {
            if (err <= 0) err += dx2;
            else { err += err_dec; x += x_step; }
            if (with_z) z += dz;
            r += dr; g += dg; b += db;
            row += EDGE_ROW_BYTES;
            mem_w32(row + 0u, (uint32_t)(x << 12));
            if (with_z) mem_w32(row + 8u, (uint32_t)z);
            mem_w32(row + 12u, pack_rgb444_fp12(r, g, b));
        }
    }
}

bool decomp_rast_edge_r_gour_z(Cpu *cpu) {
    RastVert v0, v1;
    read_vert20(cpu->r[1], &v0);
    read_vert20(cpu->r[2], &v1);
    edge_walk_gour(cpu->r[0], &v0, &v1, true, true);
    return true;
}

bool decomp_rast_edge_l_gour_z(Cpu *cpu) {
    RastVert v0, v1;
    read_vert20(cpu->r[1], &v0);
    read_vert20(cpu->r[2], &v1);
    edge_walk_gour(cpu->r[0], &v0, &v1, false, true);
    return true;
}

bool decomp_rast_edge_r_gour_noz(Cpu *cpu) {
    RastVert v0, v1;
    read_vert20(cpu->r[1], &v0);
    read_vert20(cpu->r[2], &v1);
    edge_walk_gour(cpu->r[0], &v0, &v1, true, false);
    return true;
}

bool decomp_rast_edge_l_gour_noz(Cpu *cpu) {
    RastVert v0, v1;
    read_vert20(cpu->r[1], &v0);
    read_vert20(cpu->r[2], &v1);
    edge_walk_gour(cpu->r[0], &v0, &v1, false, false);
    return true;
}

static void edge_walk_alpha_gour(uint32_t rend, const RastVert *v0, const RastVert *v1, bool is_right) {
    uint32_t tbl = mem_r32(rend + 0x238u);
    uint32_t side_off = is_right ? 0x14u : 0x00u;

    int32_t x0 = fp12_round(v0->x), y0 = fp12_round(v0->y), z0 = v0->z;
    int32_t x1 = fp12_round(v1->x), y1 = fp12_round(v1->y), z1 = v1->z;
    uint32_t c0 = v0->col, c1 = v1->col;

    int32_t dx = x1 - x0, dy = y1 - y0, dz_tot = z1 - z0;
    int32_t x = x0, y = y0, z = z0;

    if (iabs32(dx) > iabs32(dy)) {
        if (dx < 0) {
            dx = x0 - x1; dy = y0 - y1; dz_tot = z0 - z1;
            x = x1; y = y1; z = z1;
            uint32_t tc = c0; c0 = c1; c1 = tc;
        }
        uint32_t row = tbl + (uint32_t)y * EDGE_ROW_BYTES + side_off;
        int32_t y_step = EDGE_ROW_BYTES;
        if (dy < 0) { y_step = -(int32_t)EDGE_ROW_BYTES; dy = -dy; }
        int32_t dy2 = dy << 1;
        int32_t err = dy2 - dx;
        int32_t err_dec = (dy - dx) << 1;
        /* Original uses 0x10000/dx (16.16 precision) for dz and RGBA deltas */
        int32_t inv = div_s32(0x10000, dx);
        int32_t dz = fp12_mul(dz_tot, inv);
        int32_t dr = fp12_mul((((int32_t)(c1 & 0xF00u)  >> 8)  - ((int32_t)(c0 & 0xF00u)  >> 8))  << 12, inv);
        int32_t dg = fp12_mul((((int32_t)(c1 & 0x0F0u)  >> 4)  - ((int32_t)(c0 & 0x0F0u)  >> 4))  << 12, inv);
        int32_t db = fp12_mul((((int32_t)(c1 & 0x00Fu))        - ((int32_t)(c0 & 0x00Fu)))        << 12, inv);
        int32_t da = fp12_mul((((int32_t)(c1 & 0xF000u) >> 12) - ((int32_t)(c0 & 0xF000u) >> 12)) << 12, inv);
        int32_t r = (int32_t)((c0 & 0xF00u)  << 8);
        int32_t g = (int32_t)((c0 & 0x0F0u)  << 12);
        int32_t b = (int32_t)((c0 & 0x00Fu)  << 16);
        int32_t a = (int32_t)((c0 & 0xF000u) << 4);

        mem_w32(row + 0u, (uint32_t)(x << 12));
        mem_w32(row + 8u, (uint32_t)z);
        mem_w32(row + 12u, is_right ? pack_argb4444_fp16(a, r, g, b)
                                    : pack_argb4444_fp16_quirk0(a, r, g, b));

        for (int32_t i = dx; i != 0; i--) {
            if (err <= 0) {
                err += dy2;
            } else {
                err += err_dec;
                if (is_right) {
                    mem_w32(row + 0u, (uint32_t)(x << 12));
                    mem_w32(row + 8u, (uint32_t)z);
                    mem_w32(row + 12u, pack_argb4444_fp16(a, r, g, b));
                    row = (uint32_t)((int32_t)row + y_step);
                } else {
                    row = (uint32_t)((int32_t)row + y_step);
                    mem_w32(row + 0u, (uint32_t)((x + 1) << 12));
                    mem_w32(row + 8u, (uint32_t)z);
                    mem_w32(row + 12u, pack_argb4444_fp16(a, r, g, b));
                }
            }
            x++;
            z += dz; r += dr; g += dg; b += db; a += da;
        }
        if (is_right) {
            mem_w32(row + 0u, (uint32_t)(x << 12));
            mem_w32(row + 8u, (uint32_t)z);
            mem_w32(row + 12u, pack_argb4444_fp16(a, r, g, b));
        }
    } else {
        if (y > y1) {
            dx = x0 - x1; dy = y0 - y1; dz_tot = z0 - z1;
            x = x1; y = y1; z = z1;
            uint32_t tc = c0; c0 = c1; c1 = tc;
        }
        uint32_t row = tbl + (uint32_t)y * EDGE_ROW_BYTES + side_off;
        int32_t x_step = 1;
        if (dx < 0) { x_step = -1; dx = -dx; }
        int32_t dx2 = dx << 1;
        int32_t err = dx2 - dy;
        int32_t err_dec = (dx - dy) << 1;
        int32_t dz = 0, dr = 0, dg = 0, db = 0, da = 0;
        if (dy != 0) {
            int32_t inv = div_s32(0x10000, dy);
            dz = fp12_mul(dz_tot, inv);
            dr = fp12_mul((((int32_t)(c1 & 0xF00u)  >> 8)  - ((int32_t)(c0 & 0xF00u)  >> 8))  << 12, inv);
            dg = fp12_mul((((int32_t)(c1 & 0x0F0u)  >> 4)  - ((int32_t)(c0 & 0x0F0u)  >> 4))  << 12, inv);
            db = fp12_mul((((int32_t)(c1 & 0x00Fu))        - ((int32_t)(c0 & 0x00Fu)))        << 12, inv);
            da = fp12_mul((((int32_t)(c1 & 0xF000u) >> 12) - ((int32_t)(c0 & 0xF000u) >> 12)) << 12, inv);
        }
        int32_t r = (int32_t)((c0 & 0xF00u)  << 8);
        int32_t g = (int32_t)((c0 & 0x0F0u)  << 12);
        int32_t b = (int32_t)((c0 & 0x00Fu)  << 16);
        int32_t a = (int32_t)((c0 & 0xF000u) << 4);

        mem_w32(row + 0u, (uint32_t)(x << 12));
        mem_w32(row + 8u, (uint32_t)z);
        mem_w32(row + 12u, pack_argb4444_fp16(a, r, g, b));

        for (int32_t i = dy; i != 0; i--) {
            if (err <= 0) err += dx2;
            else { err += err_dec; x += x_step; }
            z += dz; r += dr; g += dg; b += db; a += da;
            row += EDGE_ROW_BYTES;
            mem_w32(row + 0u, (uint32_t)(x << 12));
            mem_w32(row + 8u, (uint32_t)z);
            mem_w32(row + 12u, pack_argb4444_fp16(a, r, g, b));
        }
    }
}

bool decomp_rast_edge_l_alpha_gour(Cpu *cpu) {
    RastVert v0, v1;
    read_vert20(cpu->r[1], &v0);
    read_vert20(cpu->r[2], &v1);
    edge_walk_alpha_gour(cpu->r[0], &v0, &v1, false);
    return true;
}

bool decomp_rast_edge_r_alpha_gour(Cpu *cpu) {
    RastVert v0, v1;
    read_vert20(cpu->r[1], &v0);
    read_vert20(cpu->r[2], &v1);
    edge_walk_alpha_gour(cpu->r[0], &v0, &v1, true);
    return true;
}

/* =========================================================================
 * Gouraud & Alpha-Gouraud Span Fillers (0x10077064, 0x100783EC, 0x100738AC)
 * ========================================================================= */
static void fill_spans_gour_noz(uint32_t rend, uint32_t tbl) {
    uint32_t fb = mem_r32(rend + 0x274u);
    int32_t count = (int32_t)mem_r32(tbl + 0x10u);
    int32_t y     = (int32_t)mem_r32(tbl + 0x04u);

    uint32_t fp_row = fb + (uint32_t)(y * FB_STRIDE_PX) * 2u;
    uint32_t row = tbl + (uint32_t)y * EDGE_ROW_BYTES;

    do {
        int32_t x0 = (int32_t)mem_r32(row + 0x00u);
        int32_t x1 = (int32_t)mem_r32(row + 0x14u);
        int32_t dx = x1 - x0;
        if (dx >= 0) {
            uint32_t fp = fp_row + (uint32_t)(x0 >> 12) * 2u;
            int32_t c0 = (int32_t)mem_r32(row + 0x0Cu);
            int32_t c1 = (int32_t)mem_r32(row + 0x20u);
            mem_w16(fp, (uint16_t)c0);

            int32_t steps = dx >> 12;
            if (steps >= 1) {
                int32_t r0n = (c0 >> 8) & 0xF, g0n = (c0 >> 4) & 0xF, b0n = c0 & 0xF;
                int32_t inv = div_s32(0x1000, steps);
                int32_t dr = (((c1 >> 8) & 0xF) - r0n) * inv;
                int32_t dg = (((c1 >> 4) & 0xF) - g0n) * inv;
                int32_t db = ((c1 & 0xF) - b0n) * inv;
                int32_t r = r0n << 12, g = g0n << 12, b = b0n << 12;
                int32_t rem = steps - 1;
                do {
                    r += dr; g += dg; b += db;
                    fp += 2u;
                    mem_w16(fp, pack_gour_line_px(r, g, b));
                } while (--rem >= 0);
            }
        }
        fp_row += FB_STRIDE_BYTES;
        row += EDGE_ROW_BYTES;
    } while (--count >= 0);
}

bool decomp_rast_span_gour_noz(Cpu *cpu) {
    fill_spans_gour_noz(cpu->r[0], cpu->r[1]);
    return true;
}

static void fill_spans_gour_z(uint32_t rend, uint32_t tbl) {
    uint32_t zbuf = mem_r32(rend + 0x248u);
    uint32_t fb   = mem_r32(rend + 0x274u);
    int32_t count = (int32_t)mem_r32(tbl + 0x10u);
    int32_t y     = (int32_t)mem_r32(tbl + 0x04u);

    uint32_t zp_row = zbuf + (uint32_t)(y * FB_STRIDE_PX) * 4u;
    uint32_t fp_row = fb   + (uint32_t)(y * FB_STRIDE_PX) * 2u;
    uint32_t row = tbl + (uint32_t)y * EDGE_ROW_BYTES;

    do {
        int32_t x0 = (int32_t)mem_r32(row + 0x00u);
        int32_t x1 = (int32_t)mem_r32(row + 0x14u);
        int32_t dx = x1 - x0;
        if (dx >= 0) {
            int32_t sx = x0 >> 12;
            uint32_t zp = zp_row + (uint32_t)sx * 4u;
            uint32_t fp = fp_row + (uint32_t)sx * 2u;
            int32_t z  = (int32_t)mem_r32(row + 0x08u);
            int32_t c0 = (int32_t)mem_r32(row + 0x0Cu);
            int32_t z1 = (int32_t)mem_r32(row + 0x1Cu);
            int32_t c1 = (int32_t)mem_r32(row + 0x20u);

            /* Pixel 0: original asm does strgt r0, [sl] (preserves old zbuf) */
            if ((int32_t)mem_r32(zp) > z) {
                mem_w16(fp, (uint16_t)c0);
            }

            int32_t steps = dx >> 12;
            if (steps >= 1) {
                int32_t r0n = (c0 >> 8) & 0xF, g0n = (c0 >> 4) & 0xF, b0n = c0 & 0xF;
                int32_t inv = div_s32(0x1000, steps);
                int32_t dz = fp12_mul(z1 - z, inv);
                int32_t dr = (((c1 >> 8) & 0xF) - r0n) * inv;
                int32_t dg = (((c1 >> 4) & 0xF) - g0n) * inv;
                int32_t db = ((c1 & 0xF) - b0n) * inv;
                int32_t r = r0n << 12, g = g0n << 12, b = b0n << 12;
                int32_t rem = steps - 1;
                do {
                    r += dr; g += dg; z += dz; b += db;
                    zp += 4u; fp += 2u;
                    if ((int32_t)mem_r32(zp) > z) {
                        mem_w32(zp, (uint32_t)z);
                        mem_w16(fp, pack_gour_line_px(r, g, b));
                    }
                } while (--rem >= 0);
            }
        }
        zp_row += ZB_STRIDE_BYTES;
        fp_row += FB_STRIDE_BYTES;
        row += EDGE_ROW_BYTES;
    } while (--count >= 0);
}

/* =========================================================================
 * Gouraud & Alpha-Gouraud Triangle Rasterizers (0x100768A0, 0x10078510, 0x10073110)
 * ========================================================================= */

/* 0x100768A0 (+ inline asm 0x10077064): Gouraud Z-Buffered Triangle */
bool decomp_rast_tri_gour_z(Cpu *cpu) {
    uint32_t rend = cpu->r[0];
    uint32_t pp   = cpu->r[1];
    uint32_t vp   = mem_r32(pp);
    mem_w32(pp, vp + 0x3Cu);

    RastVert v0, v1, v2;
    read_vert20(vp + 0x00u, &v0);
    read_vert20(vp + 0x14u, &v1);
    read_vert20(vp + 0x28u, &v2);
    sort_tri_y(&v0, &v1, &v2);

    int32_t ymin = fp12_round(v0.y);
    int32_t ymax = fp12_round(v2.y);
    int32_t zbias = (int32_t)mem_r32(rend + 0x250u);

    if ((v0.outcode | v1.outcode | v2.outcode) != 0) {
        int32_t winding = (tri_cross_px(&v0, &v1, &v2) > 0) ? 1 : -1;
        RastVert poly[16];
        poly[0] = v0; poly[1] = v1; poly[2] = v2;
        int n = clip_polygon_gour(cpu, rend, poly, 3, false);
        if (n == 0) return true;

        ymin = 0xD0;
        ymax = 0;
        for (int i = 0; i < n; i++) poly[i].z -= zbias;

        for (int i = 0; i < n; i++) {
            int j = (i + 1 < n) ? (i + 1) : 0;
            const RastVert *a = &poly[i], *b = &poly[j];
            if (a->y > (ymax << 12)) ymax = fp12_round(a->y);
            if (a->y < (ymin << 12)) ymin = fp12_round(a->y);

            int32_t dy = b->y - a->y;
            if (dy == 0) continue;
            if (dy < 0) {
                const RastVert *t = a; a = b; b = t;
                if (dy <= -0xD0000) continue;
            } else {
                if (dy >= 0xD0000) continue;
            }
            int32_t side = winding * dy;
            if (side > 0) {
                edge_walk_gour(rend, a, b, false, true);
            } else {
                if (side >= 0) edge_walk_gour(rend, a, b, false, true);
                edge_walk_gour(rend, a, b, true, true);
            }
        }
    } else {
        v0.z -= zbias; v1.z -= zbias; v2.z -= zbias;
        int32_t y0r = fp12_round(v0.y), y1r = fp12_round(v1.y), y2r = fp12_round(v2.y);
        if (y0r == y1r) {
            if (v0.x < v1.x) {
                edge_walk_gour(rend, &v0, &v2, false, true);
                edge_walk_gour(rend, &v1, &v2, true, true);
            } else {
                edge_walk_gour(rend, &v0, &v2, true, true);
                edge_walk_gour(rend, &v1, &v2, false, true);
            }
        } else if (y1r == y2r) {
            if (v1.x < v2.x) {
                edge_walk_gour(rend, &v0, &v1, false, true);
                edge_walk_gour(rend, &v0, &v2, true, true);
            } else {
                edge_walk_gour(rend, &v0, &v1, true, true);
                edge_walk_gour(rend, &v0, &v2, false, true);
            }
        } else {
            if (tri_cross_px(&v0, &v1, &v2) < 0) {
                edge_walk_gour(rend, &v0, &v2, false, true);
                edge_walk_gour(rend, &v0, &v1, true, true);
                edge_walk_gour(rend, &v1, &v2, true, true);
            } else {
                edge_walk_gour(rend, &v0, &v2, true, true);
                edge_walk_gour(rend, &v0, &v1, false, true);
                edge_walk_gour(rend, &v1, &v2, false, true);
            }
        }
    }

    uint32_t tbl = mem_r32(rend + 0x238u);
    mem_w32(tbl + 0x04u, (uint32_t)ymin);
    mem_w32(tbl + 0x10u, (uint32_t)(ymax - ymin));
    fill_spans_gour_z(rend, tbl);
    return true;
}

/* 0x10078510: Gouraud No-Z Triangle */
bool decomp_rast_tri_gour_noz(Cpu *cpu) {
    uint32_t rend = cpu->r[0];
    uint32_t pp   = cpu->r[1];
    uint32_t vp   = mem_r32(pp);
    mem_w32(pp, vp + 0x3Cu);

    RastVert v0, v1, v2;
    read_vert20(vp + 0x00u, &v0);
    read_vert20(vp + 0x14u, &v1);
    read_vert20(vp + 0x28u, &v2);
    sort_tri_y(&v0, &v1, &v2);

    int32_t ymin = fp12_round(v0.y);
    int32_t ymax = fp12_round(v2.y);

    if ((v0.outcode | v1.outcode | v2.outcode) != 0) {
        int32_t winding = (tri_cross_px(&v0, &v1, &v2) > 0) ? 1 : -1;
        RastVert poly[16];
        poly[0] = v0; poly[1] = v1; poly[2] = v2;
        int n = clip_polygon_gour(cpu, rend, poly, 3, false);
        if (n == 0) return true;

        ymin = 0xD0;
        ymax = 0;
        for (int i = 0; i < n; i++) {
            int j = (i + 1 < n) ? (i + 1) : 0;
            const RastVert *a = &poly[i], *b = &poly[j];
            if (a->y > (ymax << 12)) ymax = fp12_round(a->y);
            if (a->y < (ymin << 12)) ymin = fp12_round(a->y);

            int32_t dy = b->y - a->y;
            if (dy == 0) continue;
            if (dy < 0) {
                const RastVert *t = a; a = b; b = t;
                if (dy <= -0xD0000) continue;
            } else {
                if (dy >= 0xD0000) continue;
            }
            int32_t side = winding * dy;
            if (side > 0) {
                edge_walk_gour(rend, a, b, false, false);
            } else {
                if (side >= 0) edge_walk_gour(rend, a, b, false, false);
                edge_walk_gour(rend, a, b, true, false);
            }
        }
    } else {
        int32_t y0r = fp12_round(v0.y), y1r = fp12_round(v1.y), y2r = fp12_round(v2.y);
        if (y0r == y1r) {
            if (v0.x < v1.x) {
                edge_walk_gour(rend, &v0, &v2, false, false);
                edge_walk_gour(rend, &v1, &v2, true, false);
            } else {
                edge_walk_gour(rend, &v0, &v2, true, false);
                edge_walk_gour(rend, &v1, &v2, false, false);
            }
        } else if (y1r == y2r) {
            if (v1.x < v2.x) {
                edge_walk_gour(rend, &v0, &v1, false, false);
                edge_walk_gour(rend, &v0, &v2, true, false);
            } else {
                edge_walk_gour(rend, &v0, &v1, true, false);
                edge_walk_gour(rend, &v0, &v2, false, false);
            }
        } else {
            if (tri_cross_px(&v0, &v1, &v2) < 0) {
                edge_walk_gour(rend, &v0, &v2, false, false);
                edge_walk_gour(rend, &v0, &v1, true, false);
                edge_walk_gour(rend, &v1, &v2, true, false);
            } else {
                edge_walk_gour(rend, &v0, &v2, true, false);
                edge_walk_gour(rend, &v0, &v1, false, false);
                edge_walk_gour(rend, &v1, &v2, false, false);
            }
        }
    }

    uint32_t tbl = mem_r32(rend + 0x238u);
    mem_w32(tbl + 0x04u, (uint32_t)ymin);
    mem_w32(tbl + 0x10u, (uint32_t)(ymax - ymin));
    fill_spans_gour_noz(rend, tbl);
    return true;
}

/* 0x10073110: Alpha-Blended Gouraud Z-Buffered Triangle */
bool decomp_rast_tri_alpha_gour(Cpu *cpu) {
    uint32_t rend = cpu->r[0];
    uint32_t pp   = cpu->r[1];
    uint32_t vp   = mem_r32(pp);
    mem_w32(pp, vp + 0x3Cu);

    RastVert v0, v1, v2;
    read_vert20(vp + 0x00u, &v0);
    read_vert20(vp + 0x14u, &v1);
    read_vert20(vp + 0x28u, &v2);
    sort_tri_y(&v0, &v1, &v2);

    int32_t ymin = fp12_round(v0.y);
    int32_t ymax = fp12_round(v2.y);
    int32_t zbias = (int32_t)mem_r32(rend + 0x250u);

    if ((v0.outcode | v1.outcode | v2.outcode) != 0) {
        int32_t winding = (tri_cross_px(&v0, &v1, &v2) > 0) ? 1 : -1;
        RastVert poly[16];
        poly[0] = v0; poly[1] = v1; poly[2] = v2;
        int n = clip_polygon_gour(cpu, rend, poly, 3, true);
        if (n == 0) return true;

        ymin = 0xD0;
        ymax = 0;
        for (int i = 0; i < n; i++) poly[i].z -= zbias;

        for (int i = 0; i < n; i++) {
            int j = (i + 1 < n) ? (i + 1) : 0;
            const RastVert *a = &poly[i], *b = &poly[j];
            if (a->y > (ymax << 12)) ymax = fp12_round(a->y);
            if (a->y < (ymin << 12)) ymin = fp12_round(a->y);

            int32_t dy = b->y - a->y;
            if (dy == 0) continue;
            if (dy < 0) {
                const RastVert *t = a; a = b; b = t;
                if (dy <= -0xD0000) continue;
            } else {
                if (dy >= 0xD0000) continue;
            }
            int32_t side = winding * dy;
            if (side > 0) {
                edge_walk_alpha_gour(rend, a, b, false);
            } else {
                if (side >= 0) edge_walk_alpha_gour(rend, a, b, false);
                edge_walk_alpha_gour(rend, a, b, true);
            }
        }
    } else {
        v0.z -= zbias; v1.z -= zbias; v2.z -= zbias;
        int32_t y0r = fp12_round(v0.y), y1r = fp12_round(v1.y), y2r = fp12_round(v2.y);
        if (y0r == y1r) {
            if (v0.x < v1.x) {
                edge_walk_alpha_gour(rend, &v0, &v2, false);
                edge_walk_alpha_gour(rend, &v1, &v2, true);
            } else {
                edge_walk_alpha_gour(rend, &v0, &v2, true);
                edge_walk_alpha_gour(rend, &v1, &v2, false);
            }
        } else if (y1r == y2r) {
            if (v1.x < v2.x) {
                edge_walk_alpha_gour(rend, &v0, &v1, false);
                edge_walk_alpha_gour(rend, &v0, &v2, true);
            } else {
                edge_walk_alpha_gour(rend, &v0, &v1, true);
                edge_walk_alpha_gour(rend, &v0, &v2, false);
            }
        } else {
            if (tri_cross_px(&v0, &v1, &v2) < 0) {
                edge_walk_alpha_gour(rend, &v0, &v2, false);
                edge_walk_alpha_gour(rend, &v0, &v1, true);
                edge_walk_alpha_gour(rend, &v1, &v2, true);
            } else {
                edge_walk_alpha_gour(rend, &v0, &v2, true);
                edge_walk_alpha_gour(rend, &v0, &v1, false);
                edge_walk_alpha_gour(rend, &v1, &v2, false);
            }
        }
    }

    uint32_t tbl  = mem_r32(rend + 0x238u);
    uint32_t zbuf = mem_r32(rend + 0x248u);
    uint32_t lut  = mem_r32(rend + 0x268u);
    uint32_t fb   = mem_r32(rend + 0x274u);
    uint8_t  blend_bg = mem_r8(rend + 0x29Au);

    int32_t rows_rem = ymax - ymin;
    uint32_t row = tbl + (uint32_t)ymin * EDGE_ROW_BYTES;
    int32_t row_px = ymin * FB_STRIDE_PX;

    for (;;) {
        int32_t x0 = (int32_t)mem_r32(row + 0x00u);
        int32_t x1 = (int32_t)mem_r32(row + 0x14u);
        int32_t span = fp12_trunc(x1 - x0);
        if (span >= 0) {
            int32_t px = row_px + fp12_round(x0);
            int32_t z  = (int32_t)mem_r32(row + 0x08u);
            uint32_t c0 = mem_r32(row + 0x0Cu);
            int32_t r  = (int32_t)((c0 & 0xF00u) << 4);
            int32_t g  = (int32_t)((c0 & 0x0F0u) << 8);
            int32_t b  = (int32_t)((c0 & 0x00Fu) << 12);
            int32_t a  = (int32_t)(c0 & 0xF000u);

            int32_t z1 = (int32_t)mem_r32(row + 0x1Cu);
            uint32_t c1 = mem_r32(row + 0x20u);
            int32_t dz = z1 - z;
            int32_t dr = (int32_t)((c1 & 0xF00u) << 4) - r;
            int32_t dg = (int32_t)((c1 & 0x0F0u) << 8) - g;
            int32_t db = (int32_t)((c1 & 0x00Fu) << 12) - b;
            int32_t da = (int32_t)(c1 & 0xF000u) - a;

            int32_t inv = (span != 0) ? div_s32(0x1000, span) : 0;
            dz = fp12_mul(dz, inv);
            dr = fp12_mul(dr, inv);
            dg = fp12_mul(dg, inv);
            db = fp12_mul(db, inv);
            da = fp12_mul(da, inv);

            uint32_t zp = zbuf + (uint32_t)px * 4u;
            uint32_t fp = fb   + (uint32_t)px * 2u;
            int32_t rem = span;
            for (;;) {
                if ((int32_t)mem_r32(zp) > z) {
                    mem_w32(zp, (uint32_t)z);
                    uint32_t fg_idx = pack_argb4444_fp12(a, r, g, b);
                    uint16_t fg = mem_r16(lut + fg_idx * 2u);
                    uint16_t bg;
                    if (blend_bg != 0) {
                        uint32_t bg_idx = (uint32_t)mem_r16(fp) | ((((uint32_t)a) & ~0xFFFu) ^ 0xF000u);
                        bg = mem_r16(lut + bg_idx * 2u);
                    } else {
                        bg = mem_r16(fp);
                    }
                    uint32_t rr = ((fg >> 8) & 0xFu) + ((bg >> 8) & 0xFu);
                    if (rr & 0x10u) rr = 0xFu;
                    uint32_t gg = ((fg >> 4) & 0xFu) + ((bg >> 4) & 0xFu);
                    if (gg & 0x10u) gg = 0xFu;
                    uint32_t bb = (fg & 0xFu) + (bg & 0xFu);
                    if (bb & 0x10u) bb = 0xFu;
                    mem_w16(fp, (uint16_t)((rr << 8) | (gg << 4) | bb));
                }
                zp += 4u; fp += 2u;
                z += dz; r += dr; g += dg; b += db; a += da;
                if (rem == 0) break;
                rem--;
            }
        }
        row += EDGE_ROW_BYTES;
        row_px += FB_STRIDE_PX;
        if (rows_rem == 0) break;
        rows_rem--;
    }
    return true;
}
