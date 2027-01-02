/*
 * Clean-room C decompilation of Snakes (6r45_1.app) UI Widget Subclasses:
 * CMenuListBox, CMenuButton, CMenuHighlightButton, Toggle/Checkbox Widgets,
 * CMenuSelector, CSideTabSelector, CSideTabButton, CKeyBindWidget,
 * CSliderWidget, CProgressBarWidget, CLabelWidget, CEditableLabelWidget,
 * CAsciiLabelWidget, CSpriteLabelWidget
 * (0x1004B770..0x1004FC5B, 0x10052F74..0x1005344B, 0x100664AC,
 *  0x10066554..0x10068163, 0x10094B04 = 71 entries).
 */
#include "ui.h"
#include "../runtime/mem.h"
#include "../renderer/gl_renderer.h"
#include <math.h>
#include <string.h>

extern void recomp_call(Cpu *cpu, uint32_t addr);

/* ================= Imported Symbian Stubs ================= */
#define IMP_BUILTIN_VEC_DELETE          0x10092D5Cu
#define IMP_BUILTIN_VEC_NEW             0x10092D9Cu
#define IMP_BUILTIN_DELETE              0x10092DDCu
#define IMP_CBASE_NEW                   0x10092DECu
#define IMP_TBUFBASE16_CTOR             0x10092E0Cu
#define IMP_TDESC16_ATC                 0x10092EECu
#define IMP_TDES16_COPY                 0x10092F0Cu
#define IMP_TDES8_COPY                  0x10092F9Cu
#define IMP_TDESC16_COMPARE             0x10092FCCu
#define IMP_TDESC8_COMPARE              0x1009323Cu
#define IMP_HBUFC16_DES                 0x1009343Cu
#define IMP_BUILTIN_NEW                 0x1009348Cu
#define IMP_TDESC16_ALLOC               0x100934CCu
#define IMP_TDES16_FILL                 0x100934DCu
#define IMP_HBUFC16_NEW                 0x100934ECu
#define IMP_HBUFC16_ASSIGN_WSTR         0x100934FCu
#define IMP_TBTSOCKADDR_CTOR            0x1009426Cu

/* ================= Internal Guest Call Targets ================= */
#define FN_REND_SET_BLEND_MASK          0x1002D0E8u
#define FN_REND_UPLOAD_VERTS            0x1002D12Cu
#define FN_REND_FLUSH_STATE             0x1002D504u
#define FN_REND_DRAW_PRIMS              0x10030620u
#define FN_REND_DRAW_ICON               0x10038508u
#define FN_REND_DRAW_WSTR               0x100388D8u
#define FN_REND_DRAW_TDESC              0x10038934u
#define FN_REND_DRAW_SPRITE             0x10038B98u
#define FN_MAT_SET_ROT_Z                0x1003BB74u
#define FN_MAT_SET_SCALE_UNIFORM        0x1003BC1Cu
#define FN_MAT_SET_TRANSLATE            0x1003BCE8u
#define FN_LIST_CTOR                    0x1004A108u
#define FN_LIST_APPEND                  0x1004A194u

/* ================= Guest Vtables & Rodata ================= */
#define VTBL_KEYBIND                    0x1009B2F0u
#define VTBL_PROGBAR                    0x1009B624u
#define VTBL_LISTBOX                    0x1009B6BCu
#define VTBL_HILITE_BTN                 0x1009B8A0u
#define VTBL_SELECTOR                   0x1009BA14u
#define VTBL_SIDETAB_BTN                0x1009BAB4u
#define VTBL_SIDETAB_SEL                0x1009BD40u
#define VTBL_LABEL                      0x1009C094u
#define VTBL_ASCIILABEL_BASE            0x1009C240u
#define VTBL_BUTTON                     0x1009C2B8u
#define VTBL_EDITLABEL                  0x1009C324u
#define VTBL_SLIDER                     0x1009C3A0u
#define VTBL_ASCIILABEL                 0x1009C42Cu

#define RO_HILITE_FILL_IDX              0x100995B8u
#define RO_HILITE_FRAME_IDX             0x10099600u
#define RO_ICON_X_SYM                   0x10099624u
#define RO_ICON_DOT_SYM                 0x10099628u
#define RO_WING1_IDX                    0x100996D8u
#define RO_WING2_IDX                    0x100996F0u

/* ================= Small Call Helpers ================= */
static inline uint32_t gcall1(Cpu *cpu, uint32_t fn, uint32_t a0) {
    cpu->r[0] = a0;
    recomp_call(cpu, fn);
    return cpu->r[0];
}
static inline uint32_t gcall2(Cpu *cpu, uint32_t fn, uint32_t a0, uint32_t a1) {
    cpu->r[0] = a0; cpu->r[1] = a1;
    recomp_call(cpu, fn);
    return cpu->r[0];
}
static inline uint32_t gcall3(Cpu *cpu, uint32_t fn, uint32_t a0, uint32_t a1, uint32_t a2) {
    cpu->r[0] = a0; cpu->r[1] = a1; cpu->r[2] = a2;
    recomp_call(cpu, fn);
    return cpu->r[0];
}
static inline uint32_t gcall4(Cpu *cpu, uint32_t fn, uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    cpu->r[0] = a0; cpu->r[1] = a1; cpu->r[2] = a2; cpu->r[3] = a3;
    recomp_call(cpu, fn);
    return cpu->r[0];
}
static inline uint32_t vcall1(Cpu *cpu, uint32_t obj, uint32_t voff, uint32_t a1) {
    uint32_t fn = mem_r32(mem_r32(obj) + voff);
    return gcall2(cpu, fn, obj, a1);
}

static inline int32_t fp12_mul(int32_t a, int32_t b) {
    return (int32_t)(((int64_t)a * (int64_t)b) >> 12);
}

static inline int32_t fp12_to_int(int32_t v) {
    if (v < 0) return ((v - 1) >> 12) + 1;
    return v >> 12;
}

static inline int32_t fp12_div_by_fp12(int32_t num, int32_t denom) {
    int32_t inv = (int32_t)0x40000000 / denom;
    return (int32_t)(((int64_t)num * (int64_t)inv) >> 18);
}

static inline void write_vert4(uint32_t va, int32_t x, int32_t y, int32_t z, int32_t w) {
    mem_w32(va + 0x0u, (uint32_t)x);
    mem_w32(va + 0x4u, (uint32_t)y);
    mem_w32(va + 0x8u, (uint32_t)z);
    mem_w32(va + 0xCu, (uint32_t)w);
}

static inline void write_identity_mat4(uint32_t mat_va) {
    for (uint32_t i = 0; i < 16u; i++) {
        mem_w32(mat_va + i * 4u, (i % 5u == 0) ? 0x1000u : 0u);
    }
}

static uint32_t lerp_rgb444_white(uint32_t rgb444, int32_t fade) {
    int32_t r_base = (int32_t)((rgb444 & 0xF00u) << 4);
    int32_t g_base = (int32_t)((rgb444 & 0x0F0u) << 8);
    int32_t b_base = (int32_t)((rgb444 & 0x00Fu) << 12);
    int32_t inv = 0x1000 - fade;
    int32_t w_part = fp12_mul(0xF000, fade);
    int32_t r = w_part + fp12_mul(r_base, inv);
    int32_t g = w_part + fp12_mul(g_base, inv);
    int32_t b = w_part + fp12_mul(b_base, inv);
    return (uint32_t)(((r >> 4) & 0xF00) | ((g >> 8) & 0x0F0) | ((b >> 12) & 0x00F));
}

static uint32_t lerp_fp12_rgb_white(int32_t r, int32_t g, int32_t b, int32_t fade, bool focused) {
    if (!focused) {
        int32_t fac = fp12_div_by_fp12(0x1000, 0x1400);
        r = fp12_mul(r, fac);
        g = fp12_mul(g, fac);
        b = fp12_mul(b, fac);
    }
    int32_t inv = 0x1000 - fade;
    int32_t w_part = fp12_mul(0xF000, fade);
    int32_t rr = w_part + fp12_mul(r, inv);
    int32_t gg = w_part + fp12_mul(g, inv);
    int32_t bb = w_part + fp12_mul(b, inv);
    return (uint32_t)(((rr >> 4) & 0xF00) | ((gg >> 8) & 0x0F0) | ((bb >> 12) & 0x00F));
}

static inline void call_menu_item_ctor(Cpu *cpu, uint32_t item, uint32_t id,
                                       int32_t x, int32_t y, int32_t w, int32_t h,
                                       uint32_t selectable) {
    uint32_t sp_save = cpu->r[13];
    cpu->r[13] -= 12u;
    mem_w32(cpu->r[13] + 0u, (uint32_t)w);
    mem_w32(cpu->r[13] + 4u, (uint32_t)h);
    mem_w32(cpu->r[13] + 8u, selectable & 0xFFu);
    cpu->r[0] = item;
    cpu->r[1] = id;
    cpu->r[2] = (uint32_t)x;
    cpu->r[3] = (uint32_t)y;
    decomp_menu_item_ctor(cpu);
    cpu->r[13] = sp_save;
}

static inline void call_rend_draw_prims(Cpu *cpu, uint32_t rend, uint32_t flags,
                                        uint32_t verts_va, uint32_t vert_cnt,
                                        uint32_t idx_va, uint32_t idx_cnt, uint32_t arg6) {
    uint32_t sp_save = cpu->r[13];
    cpu->r[13] -= 12u;
    mem_w32(cpu->r[13] + 0u, idx_va);
    mem_w32(cpu->r[13] + 4u, idx_cnt);
    mem_w32(cpu->r[13] + 8u, arg6);
    cpu->r[0] = rend;
    cpu->r[1] = flags;
    cpu->r[2] = verts_va;
    cpu->r[3] = vert_cnt;
    recomp_call(cpu, FN_REND_DRAW_PRIMS);
    cpu->r[13] = sp_save;
}

static inline void call_draw_text(Cpu *cpu, uint32_t fn, uint32_t rend,
                                  int32_t x, int32_t y, uint32_t str_va,
                                  uint32_t color, int32_t w, int32_t h,
                                  uint32_t align, uint32_t arg8, uint32_t tick) {
    uint32_t sp_save = cpu->r[13];
    cpu->r[13] -= 0x18u;
    mem_w32(cpu->r[13] + 0x00u, color);
    mem_w32(cpu->r[13] + 0x04u, (uint32_t)w);
    mem_w32(cpu->r[13] + 0x08u, (uint32_t)h);
    mem_w32(cpu->r[13] + 0x0Cu, align);
    mem_w32(cpu->r[13] + 0x10u, arg8);
    mem_w32(cpu->r[13] + 0x14u, tick);
    cpu->r[0] = rend;
    cpu->r[1] = (uint32_t)x;
    cpu->r[2] = (uint32_t)y;
    cpu->r[3] = str_va;
    recomp_call(cpu, fn);
    cpu->r[13] = sp_save;
}

static inline void call_draw_icon(Cpu *cpu, uint32_t rend, int32_t x, int32_t y,
                                  int32_t scale, uint32_t sprite_set, uint32_t sym_va,
                                  uint32_t color, uint32_t flags) {
    uint32_t sp_save = cpu->r[13];
    cpu->r[13] -= 0x10u;
    mem_w32(cpu->r[13] + 0x00u, sprite_set);
    mem_w32(cpu->r[13] + 0x04u, sym_va);
    mem_w32(cpu->r[13] + 0x08u, color);
    mem_w32(cpu->r[13] + 0x0Cu, flags);
    cpu->r[0] = rend;
    cpu->r[1] = (uint32_t)x;
    cpu->r[2] = (uint32_t)y;
    cpu->r[3] = (uint32_t)scale;
    recomp_call(cpu, FN_REND_DRAW_ICON);
    cpu->r[13] = sp_save;
}

static void build_sidetab_verts(uint32_t self, uint32_t base_off, int32_t x, int32_t y, int32_t h) {
    int32_t x_tab   = (x - 0x10) << 12;
    int32_t y0_fp   = y << 12;
    int32_t y1_fp   = (y + h) << 12;
    int32_t mid_y   = y + (h >> 1);
    int32_t yt_fp   = (mid_y - 2) << 12;
    int32_t yb_fp   = (mid_y + 2) << 12;
    int32_t x_in    = (x - 0x0A) << 12;
    int32_t x_edge  = (x - 8) << 12;

    write_vert4(self + base_off + 0x00u, 0x9000, y0_fp, 0, 0x1000);
    write_vert4(self + base_off + 0x10u, x_tab,  y0_fp, 0, 0x1000);
    write_vert4(self + base_off + 0x20u, 0x9000, y1_fp, 0, 0x1000);
    write_vert4(self + base_off + 0x30u, x_tab,  y1_fp, 0, 0x1000);
    write_vert4(self + base_off + 0x60u, 0x3000, yt_fp, 0, 0x1000);
    write_vert4(self + base_off + 0x70u, 0x3000, yb_fp, 0, 0x1000);
    write_vert4(self + base_off + 0x80u, x_in,   yt_fp, 0, 0x1000);
    write_vert4(self + base_off + 0x90u, x_in,   yb_fp, 0, 0x1000);
    write_vert4(self + base_off + 0x40u, 0,      yt_fp, 0, 0x1000);
    write_vert4(self + base_off + 0x50u, 0,      yb_fp, 0, 0x1000);
    write_vert4(self + base_off + 0xA0u, x_edge, yt_fp, 0, 0x1000);
    write_vert4(self + base_off + 0xB0u, x_edge, yb_fp, 0, 0x1000);

    mem_w32(self + 0x64u, (uint32_t)x_edge);
    mem_w32(self + 0x74u, (uint32_t)x_edge);
}

static void draw_sidetab_overlay(Cpu *cpu, uint32_t self, uint32_t rend, uint32_t verts_off) {
    mem_w8(rend + 0x288u, 0);
    write_identity_mat4(rend + 4u);

    int32_t fade = (int32_t)mem_r32(self + 0x118u);
    uint32_t bg_col = lerp_rgb444_white(mem_r32(rend + 0x2BCu), fade);

    uint32_t verts_va = self + verts_off;
    uint32_t saved_sp = cpu->r[13];
    if (gl_widescreen_active()) {
        float pl, pr;
        gl_renderer_get_proj_x(&pl, &pr);
        int32_t left_fp = (int32_t)floorf(pl - 2.0f) << 12;

        uint32_t tmp_va = saved_sp - 192u;
        cpu->r[13] = tmp_va;
        memcpy(mem_ptr(tmp_va), mem_ptr(self + verts_off), 192u);
        if ((int32_t)mem_r32(tmp_va + 0x40u) == 0 && (int32_t)mem_r32(tmp_va + 0x50u) == 0) {
            mem_w32(tmp_va + 0x40u, (uint32_t)left_fp);
            mem_w32(tmp_va + 0x50u, (uint32_t)left_fp);
        }
        verts_va = tmp_va;
    }

    gcall3(cpu, FN_REND_UPLOAD_VERTS, rend, verts_va, 12u);
    cpu->r[13] = saved_sp;
    mem_w32(rend + 0x1F8u, 0);
    mem_w8(rend + 0x200u, 0);
    mem_w32(rend + 0x1D8u, bg_col);
    mem_w32(rend + 0x1E0u, 1u);
    gcall2(cpu, FN_REND_SET_BLEND_MASK, rend, 0xFFFFFFFFu);

    if (mem_r8(self + 0xE4u) != 0) {
        uint32_t hi_col = lerp_rgb444_white(mem_r32(rend + 0x2B0u), (int32_t)mem_r32(self + 0x118u));
        mem_w32(rend + 0x1D8u, hi_col);
        mem_w32(rend + 0x1E0u, 1u);
    }

    gcall2(cpu, FN_REND_SET_BLEND_MASK, rend, 0xFFFFFFF0u);
    call_rend_draw_prims(cpu, rend, 0x122u, 0, 12u, RO_WING1_IDX, 6u, 0);
    call_rend_draw_prims(cpu, rend, 0x122u, 0, 12u, RO_WING2_IDX, 6u, 0);
    gcall1(cpu, FN_REND_FLUSH_STATE, rend);
    mem_w8(rend + 0x288u, 1u);
    gcall2(cpu, FN_REND_SET_BLEND_MASK, rend, 0xFFFFFFFFu);
}

/* ========================================================================= */
/*  0x1004B770..0x1004C2EC: CMenuListBox                                     */
/* ========================================================================= */
bool decomp_listbox_ctor(Cpu *cpu) {
    uint32_t self       = cpu->r[0];
    uint32_t id         = cpu->r[1];
    int32_t  x          = (int32_t)cpu->r[2];
    int32_t  y          = (int32_t)cpu->r[3];
    int32_t  w          = (int32_t)mem_r32(cpu->r[13] + 0x0u);
    int32_t  h          = (int32_t)mem_r32(cpu->r[13] + 0x4u);
    uint32_t max_rows   = mem_r32(cpu->r[13] + 0x8u);
    uint8_t  selectable = mem_r8(cpu->r[13] + 0xCu);

    call_menu_item_ctor(cpu, self, id, x, y, w, h, selectable);
    mem_w32(self, VTBL_LISTBOX);

    uint32_t list = gcall1(cpu, IMP_CBASE_NEW, 0x0Cu);
    if (list != 0) list = gcall1(cpu, FN_LIST_CTOR, list);
    mem_w32(self + 0x13Cu, list);
    mem_w8(self + 0x138u, 0);
    mem_w32(self + 0x140u, 0);
    mem_w32(self + 0x144u, 0);
    mem_w32(self + 0x12Cu, max_rows);
    mem_w32(self + 0x130u, 0);
    mem_w32(self + 0x134u, 0);

    cpu->r[0] = self;
    return true;
}

bool decomp_listbox_dtor(Cpu *cpu) {
    uint32_t self  = cpu->r[0];
    uint32_t flags = cpu->r[1];

    mem_w32(self, VTBL_LISTBOX);
    decomp_listbox_clear(cpu);

    uint32_t list = mem_r32(self + 0x13Cu);
    if (list != 0) vcall1(cpu, list, 8u, 3u);

    cpu->r[0] = self; cpu->r[1] = flags;
    return decomp_menu_item_dtor(cpu);
}

bool decomp_listbox_clear(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t node = mem_r32(mem_r32(self + 0x13Cu) + 4u);
    while (node != 0) {
        uint32_t prev = mem_r32(node + 4u);
        uint32_t entry = mem_r32(node + 0x10u);
        if (entry != 0) {
            uint32_t dev = mem_r32(entry);
            if (dev != 0) gcall1(cpu, IMP_BUILTIN_DELETE, dev);
            gcall1(cpu, IMP_BUILTIN_DELETE, entry);
        }
        vcall1(cpu, node, 8u, 3u);
        node = prev;
    }
    mem_w32(self + 0x144u, 0);
    mem_w32(self + 0x140u, 0);
    mem_w32(self + 0x130u, 0);
    return true;
}

bool decomp_listbox_clamp_scroll(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    int32_t idx = 0;
    uint32_t node = mem_r32(mem_r32(self + 0x13Cu) + 8u);
    uint32_t cur  = mem_r32(self + 0x144u);
    while (node != 0 && node != cur) {
        idx++;
        node = mem_r32(node + 8u);
    }

    int32_t max_rows = (int32_t)mem_r32(self + 0x12Cu);
    int32_t scroll   = (int32_t)mem_r32(self + 0x130u);
    if (idx >= scroll + max_rows) {
        scroll = idx - (max_rows - 1);
    } else if (idx < scroll) {
        scroll = idx;
    }
    if (scroll < 0) scroll = 0;
    mem_w32(self + 0x130u, (uint32_t)scroll);
    return true;
}

bool decomp_listbox_handle_key(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    int32_t  key  = (int32_t)cpu->r[1];

    if (mem_r8(self + 0x138u) == 0) {
        if (key == 0x35 || key == 0xA4 || key == 0xA7) {
            uint32_t list = mem_r32(self + 0x13Cu);
            if (mem_r32(list + 8u) == 0 && mem_r32(list + 4u) == 0) {
                cpu->r[0] = 1u;
                return true;
            }
            if (mem_r32(self + 0x144u) == 0) {
                mem_w32(self + 0x144u, mem_r32(list + 8u));
            }
            mem_w8(self + 0x138u, 1u);
            mem_w32(self + 0x140u, 0);
            cpu->r[0] = 1u;
            return true;
        }
        cpu->r[0] = 0;
        return true;
    }

    if (key == 0x35 || key == 0xA4 || key == 0xA7) {
        uint32_t cur = mem_r32(self + 0x144u);
        if (cur != 0) {
            mem_w8(self + 0x138u, 0);
            uint32_t entry = mem_r32(cur + 0x10u);
            mem_w32(self + 0x140u, entry);
            uint32_t fl = mem_r32(entry + 4u);
            mem_w32(entry + 4u, fl ^ 1u);
        } else {
            mem_w32(self + 0x140u, 0);
        }
        cpu->r[0] = 1u;
        return true;
    }

    if (key == 0x37 || key == 0xA5) {
        mem_w8(self + 0x138u, 0);
        mem_w32(self + 0x140u, 0);
        cpu->r[0] = 1u;
        return true;
    }

    if (key == 0x0F || key == 0x10) {
        uint32_t old = mem_r32(self + 0x144u);
        uint32_t nxt = (old != 0) ? mem_r32(old + 4u) : 0u;
        if (nxt == 0) nxt = mem_r32(mem_r32(self + 0x13Cu) + 4u);
        if (nxt == 0) nxt = old;
        mem_w32(self + 0x144u, nxt);
        cpu->r[0] = self;
        decomp_listbox_clamp_scroll(cpu);
        cpu->r[0] = 1u;
        return true;
    }

    if (key == 0x0E || key == 0x11) {
        uint32_t old = mem_r32(self + 0x144u);
        uint32_t nxt = (old != 0) ? mem_r32(old + 8u) : 0u;
        if (nxt == 0) nxt = mem_r32(mem_r32(self + 0x13Cu) + 8u);
        if (nxt == 0) nxt = old;
        mem_w32(self + 0x144u, nxt);
        cpu->r[0] = self;
        decomp_listbox_clamp_scroll(cpu);
        cpu->r[0] = 1u;
        return true;
    }

    cpu->r[0] = 0;
    return true;
}

bool decomp_listbox_add_device(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t dev  = cpu->r[1];

    uint32_t node = mem_r32(mem_r32(self + 0x13Cu) + 4u);
    while (node != 0) {
        uint32_t entry = mem_r32(node + 0x10u);
        if (entry != 0) {
            if (gcall2(cpu, IMP_TDESC16_COMPARE, mem_r32(entry) + 0x28u, dev + 0x28u) == 0 &&
                gcall2(cpu, IMP_TDESC8_COMPARE,  mem_r32(entry),         dev) == 0) {
                return true;
            }
        }
        node = mem_r32(node + 4u);
    }

    int32_t len = (int32_t)(mem_r32(dev + 0x28u) & 0x0FFFFFFFu);
    bool has_printable = false;
    for (int32_t i = 0; i < len; i++) {
        uint32_t ch_va = gcall2(cpu, IMP_TDESC16_ATC, dev + 0x28u, (uint32_t)i);
        uint16_t ch = mem_r16(ch_va);
        if (ch > 0x20u) has_printable = true;
    }
    if (!has_printable) return true;

    uint32_t entry = gcall1(cpu, IMP_BUILTIN_NEW, 8u);
    uint32_t copy  = gcall1(cpu, IMP_BUILTIN_NEW, 0x230u);
    if (copy != 0) {
        gcall1(cpu, IMP_TBTSOCKADDR_CTOR, copy);
        gcall2(cpu, IMP_TBUFBASE16_CTOR, copy + 0x28u, 0x100u);
    }
    mem_w32(entry, copy);
    gcall2(cpu, IMP_TDES16_COPY, copy + 0x28u, dev + 0x28u);
    gcall2(cpu, IMP_TDES8_COPY,  mem_r32(entry), dev);
    mem_w32(entry + 4u, 0);
    gcall2(cpu, FN_LIST_APPEND, mem_r32(self + 0x13Cu), entry);
    return true;
}

bool decomp_listbox_get_selected(Cpu *cpu) {
    cpu->r[0] = mem_r32(cpu->r[0] + 0x140u);
    return true;
}

bool decomp_listbox_draw(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t rend = cpu->r[1];

    uint32_t saved_pulse = mem_r32(self + 0x11Cu);
    if (mem_r8(self + 0x138u) != 0) mem_w32(self + 0x11Cu, 0x1000u);

    decomp_menu_item_draw(cpu);
    mem_w32(self + 0x11Cu, saved_pulse);

    if (mem_r8(self + 0x120u) != 0) return true;

    bool has_more = false;
    int32_t idx = 0;
    uint32_t node = mem_r32(mem_r32(self + 0x13Cu) + 8u);
    while (node != 0) {
        int32_t scroll = (int32_t)mem_r32(self + 0x130u);
        if (idx >= scroll) {
            uint32_t entry = mem_r32(node + 0x10u);
            int32_t row_y = (int32_t)mem_r32(self + 8u) + (idx - scroll) * 20;
            uint32_t col, align;
            if (mem_r8(self + 0x138u) != 0) {
                int32_t p = fp12_mul(0xF000, (int32_t)mem_r32(self + 0x11Cu));
                uint32_t c_hi = (uint32_t)(((p >> 4) & 0xF00) | ((p >> 8) & 0x0F0) | ((p >> 12) & 0x00F));
                uint32_t c_lo = 0x666u;
                if ((mem_r8(entry + 4u) & 1u) != 0) {
                    c_hi = 0xF0u;
                    c_lo = 0xA0u;
                }
                if (mem_r32(self + 0x144u) == node) {
                    col = c_hi; align = 1u;
                } else {
                    col = c_lo; align = 0u;
                }
            } else {
                if (mem_r32(self + 0x140u) == entry) {
                    col = 0xAAAu; align = 1u;
                } else {
                    col = 0x888u; align = 0u;
                }
            }
            call_draw_text(cpu, FN_REND_DRAW_TDESC, rend,
                           (int32_t)mem_r32(self + 0x0Cu) + 6, row_y,
                           mem_r32(entry) + 0x28u, col,
                           (int32_t)mem_r32(self + 0x10u) - 0x0C, 0x14,
                           align, 0, mem_r32(self + 0x134u));
        }
        idx++;
        if (idx - (int32_t)mem_r32(self + 0x130u) >= (int32_t)mem_r32(self + 0x12Cu)) {
            if (mem_r32(node + 8u) != 0) has_more = true;
            break;
        }
        node = mem_r32(node + 8u);
    }

    mem_w8(rend + 0x288u, 0);
    mem_w32(rend + 0x1F8u, 0);
    gcall2(cpu, FN_REND_SET_BLEND_MASK, rend, 0xFFFFFFFDu);
    mem_w8(rend + 0x200u, 0);

    uint32_t arrow_col = (mem_r8(self + 0x138u) != 0) ? mem_r32(rend + 0x2B0u) : mem_r32(rend + 0x2B4u);

    /* Allocate 3 verts (0x30 bytes) + 3 fill idx (0x0C) + 6 line idx (0x18) on guest stack */
    uint32_t sp_save = cpu->r[13];
    cpu->r[13] -= 0x54u;
    uint32_t v_va    = cpu->r[13];
    uint32_t fill_va = v_va + 0x30u;
    uint32_t line_va = v_va + 0x3Cu;

    write_vert4(v_va + 0x00u,  0x2000, 0xF000, 0, 0x1000);
    write_vert4(v_va + 0x10u,  0,      0,      0, 0x1000);
    write_vert4(v_va + 0x20u, -0x2000, 0xF000, 0, 0x1000);

    mem_w32(fill_va + 0x00u, 0u); mem_w32(fill_va + 0x04u, 1u); mem_w32(fill_va + 0x08u, 2u);
    mem_w32(line_va + 0x00u, 0u); mem_w32(line_va + 0x04u, 1u);
    mem_w32(line_va + 0x08u, 1u); mem_w32(line_va + 0x0Cu, 2u);
    mem_w32(line_va + 0x10u, 2u); mem_w32(line_va + 0x14u, 0u);

    mem_w32(rend + 0x1D8u, arrow_col);
    mem_w32(rend + 0x1E0u, 1u);

    if (mem_r32(self + 0x130u) != 0) {
        write_identity_mat4(rend + 4u);
        int32_t x = (int32_t)mem_r32(self + 0x0Cu);
        int32_t y = (int32_t)mem_r32(self + 0x08u);
        int32_t w = (int32_t)mem_r32(self + 0x10u);

        gcall4(cpu, FN_MAT_SET_TRANSLATE, rend + 4u, (uint32_t)((x + 3) << 12), (uint32_t)((y + 3) << 12), 0);
        call_rend_draw_prims(cpu, rend, 0x31u,  v_va, 3u, fill_va, 3u, 0);
        call_rend_draw_prims(cpu, rend, 0x121u, v_va, 3u, line_va, 6u, 0);

        gcall4(cpu, FN_MAT_SET_TRANSLATE, rend + 4u, (uint32_t)((x + w - 3) << 12), (uint32_t)((y + 3) << 12), 0);
        call_rend_draw_prims(cpu, rend, 0x31u,  v_va, 3u, fill_va, 3u, 0);
        call_rend_draw_prims(cpu, rend, 0x121u, v_va, 3u, line_va, 6u, 0);
    }

    mem_w32(rend + 0x1D8u, arrow_col);
    mem_w32(rend + 0x1E0u, 1u);

    if (has_more) {
        mem_w32(v_va + 0x04u, (uint32_t)(-0xF000));
        mem_w32(v_va + 0x24u, (uint32_t)(-0xF000));
        write_identity_mat4(rend + 4u);
        int32_t x = (int32_t)mem_r32(self + 0x0Cu);
        int32_t y = (int32_t)mem_r32(self + 0x08u);
        int32_t w = (int32_t)mem_r32(self + 0x10u);
        int32_t h = (int32_t)mem_r32(self + 0x14u);

        gcall4(cpu, FN_MAT_SET_TRANSLATE, rend + 4u, (uint32_t)((x + 3) << 12), (uint32_t)((y + h - 3) << 12), 0);
        call_rend_draw_prims(cpu, rend, 0x31u,  v_va, 3u, fill_va, 3u, 0);
        call_rend_draw_prims(cpu, rend, 0x121u, v_va, 3u, line_va, 6u, 0);

        gcall4(cpu, FN_MAT_SET_TRANSLATE, rend + 4u, (uint32_t)((x + w - 3) << 12), (uint32_t)((y + h - 3) << 12), 0);
        call_rend_draw_prims(cpu, rend, 0x31u,  v_va, 3u, fill_va, 3u, 0);
        call_rend_draw_prims(cpu, rend, 0x121u, v_va, 3u, line_va, 6u, 0);
    }

    cpu->r[13] = sp_save;
    mem_w8(rend + 0x288u, 1u);
    gcall2(cpu, FN_REND_SET_BLEND_MASK, rend, 0xFFFFFFFFu);
    return true;
}

bool decomp_listbox_update(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    decomp_menu_item_update(cpu);
    mem_w32(self + 0x134u, mem_r32(self + 0x134u) + 1u);
    return true;
}

/* ========================================================================= */
/*  0x1004C2F0..0x1004C4B3: CMenuButton                                      */
/* ========================================================================= */
bool decomp_button_ctor_des(Cpu *cpu) {
    uint32_t self       = cpu->r[0];
    uint32_t id         = cpu->r[1];
    int32_t  x          = (int32_t)cpu->r[2];
    int32_t  y          = (int32_t)cpu->r[3];
    int32_t  w          = (int32_t)mem_r32(cpu->r[13] + 0x0u);
    int32_t  h          = (int32_t)mem_r32(cpu->r[13] + 0x4u);
    uint32_t des_va     = mem_r32(cpu->r[13] + 0x8u);
    uint8_t  selectable = mem_r8(cpu->r[13] + 0xCu);

    call_menu_item_ctor(cpu, self, id, x, y, w, h, selectable);
    mem_w32(self, VTBL_BUTTON);
    mem_w32(self + 0x138u, 0);
    mem_w32(self + 0x130u, 0);
    mem_w32(self + 0x12Cu, des_va);
    mem_w32(self + 0x134u, 0);
    cpu->r[0] = self;
    return true;
}

bool decomp_button_ctor_wstr(Cpu *cpu) {
    uint32_t self       = cpu->r[0];
    uint32_t id         = cpu->r[1];
    int32_t  x          = (int32_t)cpu->r[2];
    int32_t  y          = (int32_t)cpu->r[3];
    int32_t  w          = (int32_t)mem_r32(cpu->r[13] + 0x0u);
    int32_t  h          = (int32_t)mem_r32(cpu->r[13] + 0x4u);
    uint32_t wstr_va    = mem_r32(cpu->r[13] + 0x8u);
    uint8_t  selectable = mem_r8(cpu->r[13] + 0xCu);

    call_menu_item_ctor(cpu, self, id, x, y, w, h, selectable);
    mem_w32(self, VTBL_BUTTON);
    mem_w32(self + 0x138u, 0);
    mem_w32(self + 0x130u, wstr_va);
    mem_w32(self + 0x12Cu, 0);
    mem_w32(self + 0x134u, 0);
    cpu->r[0] = self;
    return true;
}

bool decomp_button_dtor(Cpu *cpu) {
    mem_w32(cpu->r[0], VTBL_BUTTON);
    return decomp_menu_item_dtor(cpu);
}

bool decomp_button_draw(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t rend = cpu->r[1];

    mem_w8(rend + 0x288u, 0);
    decomp_menu_item_draw(cpu);

    if (mem_r8(self + 0x120u) == 0) {
        uint32_t wstr = mem_r32(self + 0x130u);
        uint32_t fn   = (wstr != 0) ? FN_REND_DRAW_WSTR : FN_REND_DRAW_TDESC;
        uint32_t str  = (wstr != 0) ? wstr : mem_r32(self + 0x12Cu);
        call_draw_text(cpu, fn, rend,
                       (int32_t)mem_r32(self + 0xECu),
                       (int32_t)mem_r32(self + 0xE8u),
                       str, mem_r32(rend + 0x1D8u),
                       (int32_t)mem_r32(self + 0xF0u),
                       (int32_t)mem_r32(self + 0xF4u),
                       1u, 0u, mem_r32(self + 0x138u));
    }
    mem_w8(rend + 0x288u, 1u);
    return true;
}

bool decomp_button_update(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    mem_w32(self + 0x138u, mem_r32(self + 0x138u) + 1u);
    return decomp_menu_item_update(cpu);
}

bool decomp_button_translate(Cpu *cpu) { return decomp_menu_item_translate(cpu); }
bool decomp_button_resize(Cpu *cpu)    { return decomp_menu_item_resize(cpu); }

/* ========================================================================= */
/*  0x1004C4B4..0x1004CCD3: CMenuHighlightButton                             */
/* ========================================================================= */
bool decomp_hilite_btn_ctor(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    decomp_button_ctor_des(cpu);
    mem_w32(self, VTBL_HILITE_BTN);
    cpu->r[0] = self;
    return true;
}

bool decomp_hilite_btn_dtor(Cpu *cpu) {
    mem_w32(cpu->r[0], VTBL_HILITE_BTN);
    return decomp_button_dtor(cpu);
}

bool decomp_hilite_btn_draw(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t rend = cpu->r[1];

    mem_w8(rend + 0x288u, 0);
    write_identity_mat4(rend + 4u);

    int32_t fade = (int32_t)mem_r32(self + 0x118u);
    uint32_t bg_col = lerp_rgb444_white(mem_r32(rend + 0x2BCu), fade);

    gcall3(cpu, FN_REND_UPLOAD_VERTS, rend, self + 0x24u, 12u);
    mem_w32(rend + 0x1F8u, 0);
    mem_w8(rend + 0x200u, 0);
    mem_w32(rend + 0x1D8u, bg_col);
    mem_w32(rend + 0x1E0u, 1u);
    gcall2(cpu, FN_REND_SET_BLEND_MASK, rend, 0xFFFFFFFFu);
    call_rend_draw_prims(cpu, rend, 0x31u, 0, 12u, RO_HILITE_FILL_IDX, 0x12u, 0);

    if (mem_r8(self + 0xE4u) != 0) {
        uint32_t col = lerp_rgb444_white(mem_r32(rend + 0x2B0u), (int32_t)mem_r32(self + 0x118u));
        mem_w32(rend + 0x1D8u, col);
        mem_w32(rend + 0x1E0u, 1u);
        gcall2(cpu, FN_REND_SET_BLEND_MASK, rend, 0xFFFFFFF0u);
        call_rend_draw_prims(cpu, rend, 0x122u, 0, 12u, RO_HILITE_FRAME_IDX, 9u, 0);
    } else {
        uint32_t col = lerp_rgb444_white(mem_r32(rend + 0x2B4u), (int32_t)mem_r32(self + 0x118u));
        mem_w32(rend + 0x1D8u, col);
        mem_w32(rend + 0x1E0u, 1u);
    }

    gcall1(cpu, FN_REND_FLUSH_STATE, rend);
    if (mem_r8(self + 0x120u) == 0) {
        uint32_t wstr = mem_r32(self + 0x130u);
        uint32_t fn   = (wstr != 0) ? FN_REND_DRAW_WSTR : FN_REND_DRAW_TDESC;
        uint32_t str  = (wstr != 0) ? wstr : mem_r32(self + 0x12Cu);
        call_draw_text(cpu, fn, rend,
                       (int32_t)mem_r32(self + 0xECu),
                       (int32_t)mem_r32(self + 0xE8u),
                       str, mem_r32(rend + 0x1D8u),
                       (int32_t)mem_r32(self + 0xF0u),
                       (int32_t)mem_r32(self + 0xF4u),
                       1u, 0u, 0u);
    }

    mem_w8(rend + 0x288u, 1u);
    gcall2(cpu, FN_REND_SET_BLEND_MASK, rend, 0xFFFFFFFFu);
    return true;
}

/* ========================================================================= */
/*  0x1004CCD4 / 0x1004D06C: Toggle / Checkbox Button Draw                   */
/* ========================================================================= */
bool decomp_toggle_dots_draw(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t rend = cpu->r[1];

    decomp_button_draw(cpu);
    if (mem_r8(self + 0x120u) != 0) return true;

    mem_w8(rend + 0x288u, 0);
    if (mem_r32(self + 0x134u) != 1u) return true;

    gcall2(cpu, FN_REND_SET_BLEND_MASK, rend, 0xFFFFFFFDu);
    bool focused = (mem_r8(self + 0xE4u) != 0);
    int32_t fade = (int32_t)mem_r32(self + 0x118u);
    uint32_t col = lerp_fp12_rgb_white(0, 0xF000, 0, fade, focused);

    int32_t x = (int32_t)mem_r32(self + 0xECu);
    int32_t y = (int32_t)mem_r32(self + 0xE8u);
    int32_t w = (int32_t)mem_r32(self + 0xF0u);
    uint32_t spr = mem_r32(self + 0x13Cu);

    call_draw_icon(cpu, rend, x + 5,      y + 5, 0x1000, spr, RO_ICON_X_SYM, col, 0);
    call_draw_icon(cpu, rend, x + w - 15, y + 5, 0x1000, spr, RO_ICON_X_SYM, col, 0);
    gcall2(cpu, FN_REND_SET_BLEND_MASK, rend, 0xFFFFFFFFu);
    return true;
}

bool decomp_toggle_onoff_draw(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t rend = cpu->r[1];

    decomp_button_draw(cpu);
    if (mem_r8(self + 0x120u) != 0 || mem_r8(self + 0x18u) == 0) return true;

    mem_w8(rend + 0x288u, 0);
    int32_t x       = (int32_t)mem_r32(self + 0xECu);
    int32_t y       = (int32_t)mem_r32(self + 0xE8u);
    int32_t w       = (int32_t)mem_r32(self + 0xF0u);
    int32_t left_x  = x + 5;
    int32_t right_x = x + w - 15;
    int32_t icon_y  = y + 5;
    bool    focused = (mem_r8(self + 0xE4u) != 0);
    int32_t fade    = (int32_t)mem_r32(self + 0x118u);
    uint32_t spr    = mem_r32(self + 0x13Cu);

    gcall2(cpu, FN_REND_SET_BLEND_MASK, rend, 0xFFFFFFFDu);
    if (mem_r32(self + 0x134u) == 1u) {
        uint32_t c1 = lerp_fp12_rgb_white(0xF000, 0xF000, 0xF000, fade, focused);
        call_draw_icon(cpu, rend, right_x, icon_y, 0x1000, spr, RO_ICON_DOT_SYM, c1, 0);

        uint32_t c2 = lerp_fp12_rgb_white(0x7000, 0x7000, 0x7000, fade, focused);
        call_draw_icon(cpu, rend, left_x, icon_y, 0x1000, spr, RO_ICON_DOT_SYM, c2, 0);

        uint32_t c3 = lerp_fp12_rgb_white(0x7000, 0, 0, fade, focused);
        call_draw_icon(cpu, rend, left_x, icon_y, 0x1000, spr, RO_ICON_X_SYM, c3, 0);
    } else {
        uint32_t c1 = lerp_fp12_rgb_white(0x7000, 0x7000, 0x7000, fade, focused);
        call_draw_icon(cpu, rend, right_x, icon_y, 0x1000, spr, RO_ICON_DOT_SYM, c1, 0);

        uint32_t c2 = lerp_fp12_rgb_white(0xF000, 0xF000, 0xF000, fade, focused);
        call_draw_icon(cpu, rend, left_x, icon_y, 0x1000, spr, RO_ICON_DOT_SYM, c2, 0);

        uint32_t c3 = lerp_fp12_rgb_white(0xF000, 0, 0, fade, focused);
        call_draw_icon(cpu, rend, left_x, icon_y, 0x1000, spr, RO_ICON_X_SYM, c3, 0);
    }

    gcall2(cpu, FN_REND_SET_BLEND_MASK, rend, 0xFFFFFFFFu);
    return true;
}

/* ========================================================================= */
/*  0x1004E090..0x1004E6A3: CMenuSelector                                    */
/* ========================================================================= */
bool decomp_selector_draw(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t rend = cpu->r[1];

    decomp_button_draw(cpu);
    if (mem_r8(self + 0x120u) != 0 || mem_r8(self + 0x18u) == 0) return true;

    mem_w8(rend + 0x288u, 0);

    int32_t x   = (int32_t)mem_r32(self + 0x0Cu);
    int32_t w   = (int32_t)mem_r32(self + 0x10u);
    int32_t y   = (int32_t)mem_r32(self + 0x08u);
    int32_t h   = (int32_t)mem_r32(self + 0x14u);
    int32_t x2  = x + w;
    int32_t y2  = y + h;
    int32_t ym  = (y + y2) >> 1;

    uint32_t sp_save = cpu->r[13];
    cpu->r[13] -= 0x6Cu;
    uint32_t lv_va  = cpu->r[13];
    uint32_t rv_va  = lv_va + 0x30u;
    uint32_t idx_va = lv_va + 0x60u;

    write_vert4(lv_va + 0x00u, (x + 10) << 12,  (y + 5) << 12,  0, 0x1000);
    write_vert4(lv_va + 0x10u, (x + 5) << 12,   ym << 12,       0, 0x1000);
    write_vert4(lv_va + 0x20u, (x + 10) << 12,  (y2 - 5) << 12, 0, 0x1000);

    write_vert4(rv_va + 0x00u, (x2 - 10) << 12, (y + 5) << 12,  0, 0x1000);
    write_vert4(rv_va + 0x10u, (x2 - 5) << 12,  ym << 12,       0, 0x1000);
    write_vert4(rv_va + 0x20u, (x2 - 10) << 12, (y2 - 5) << 12, 0, 0x1000);

    mem_w32(idx_va + 0x00u, 0u);
    mem_w32(idx_va + 0x04u, 1u);
    mem_w32(idx_va + 0x08u, 2u);

    mem_w32(rend + 0x1F8u, 0);
    gcall2(cpu, FN_REND_SET_BLEND_MASK, rend, 0xFFFFFFFDu);
    mem_w8(rend + 0x200u, 0);

    int32_t t = (int32_t)mem_r32(self + 0x13Cu);
    int32_t g = fp12_mul(0xF000, t) + fp12_mul(0x7000, 0x1000 - t);
    uint32_t col_flash = (uint32_t)((g >> 8) & 0xF0);
    uint32_t col_dim   = 0x70u;

    uint32_t state = mem_r32(self + 0x134u);
    uint32_t left_col  = (state == 3u) ? col_flash : col_dim;
    uint32_t right_col = (state == 4u) ? col_flash : col_dim;

    mem_w32(rend + 0x1D8u, left_col);
    mem_w32(rend + 0x1E0u, 1u);
    call_rend_draw_prims(cpu, rend, 0x31u, lv_va, 3u, idx_va, 3u, 0);

    mem_w32(rend + 0x1D8u, right_col);
    mem_w32(rend + 0x1E0u, 1u);
    call_rend_draw_prims(cpu, rend, 0x31u, rv_va, 3u, idx_va, 3u, 0);

    cpu->r[13] = sp_save;
    gcall2(cpu, FN_REND_SET_BLEND_MASK, rend, 0xFFFFFFFFu);
    return true;
}

bool decomp_selector_update(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    decomp_button_update(cpu);
    int32_t fade = (int32_t)mem_r32(self + 0x13Cu);
    if ((float)fade > 0.0f) {
        mem_w32(self + 0x13Cu, (uint32_t)(fade - 0x200));
    }
    return true;
}

bool decomp_selector_handle_key(Cpu *cpu) {
    uint32_t self      = cpu->r[0];
    int32_t  key       = (int32_t)cpu->r[1];
    uint32_t is_repeat = cpu->r[2];

    if (is_repeat != 0 && mem_r8(self + 0x140u) == 0) {
        cpu->r[0] = 0;
        return true;
    }

    if (key == 0x0E) {
        mem_w32(self + 0x13Cu, 0x1000u);
        mem_w32(self + 0x134u, 3u);
        cpu->r[0] = 1u;
        return true;
    }
    if (key == 0x0F) {
        mem_w32(self + 0x13Cu, 0x1000u);
        mem_w32(self + 0x134u, 4u);
        cpu->r[0] = 1u;
        return true;
    }
    if (key == 0x35 || key == 0xA4 || key == 0xA7) {
        mem_w32(self + 0x134u, 1u);
        cpu->r[0] = 1u;
        return true;
    }

    mem_w32(self + 0x134u, 0);
    cpu->r[0] = 0;
    return true;
}

/* ========================================================================= */
/*  0x1004E6A4..0x1004FC5B: CSideTabSelector & CSideTabButton                */
/* ========================================================================= */
bool decomp_sidetab_sel_ctor(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    int32_t  x    = (int32_t)cpu->r[2];
    int32_t  y    = (int32_t)cpu->r[3];
    int32_t  h    = (int32_t)mem_r32(cpu->r[13] + 4u);

    decomp_button_ctor_des(cpu);
    mem_w32(self, VTBL_SELECTOR);
    mem_w32(self + 0x13Cu, 0);
    mem_w8(self + 0x140u, 1u);
    mem_w32(self, VTBL_SIDETAB_SEL);

    build_sidetab_verts(self, 0x144u, x, y, h);
    cpu->r[0] = self;
    return true;
}

bool decomp_sidetab_sel_draw(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t rend = cpu->r[1];
    decomp_selector_draw(cpu);
    draw_sidetab_overlay(cpu, self, rend, 0x144u);
    return true;
}

bool decomp_sidetab_sel_update(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    decomp_selector_update(cpu);
    build_sidetab_verts(self, 0x144u,
                        (int32_t)mem_r32(self + 0x0Cu),
                        (int32_t)mem_r32(self + 0x08u),
                        (int32_t)mem_r32(self + 0x14u));
    return true;
}

bool decomp_sidetab_btn_ctor(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    int32_t  x    = (int32_t)cpu->r[2];
    int32_t  y    = (int32_t)cpu->r[3];
    int32_t  h    = (int32_t)mem_r32(cpu->r[13] + 4u);

    decomp_button_ctor_des(cpu);
    mem_w32(self, VTBL_SIDETAB_BTN);

    build_sidetab_verts(self, 0x13Cu, x, y, h);
    cpu->r[0] = self;
    return true;
}

bool decomp_sidetab_btn_draw(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t rend = cpu->r[1];
    decomp_button_draw(cpu);
    draw_sidetab_overlay(cpu, self, rend, 0x13Cu);
    return true;
}

bool decomp_sidetab_btn_update(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    decomp_button_update(cpu);
    build_sidetab_verts(self, 0x13Cu,
                        (int32_t)mem_r32(self + 0x0Cu),
                        (int32_t)mem_r32(self + 0x08u),
                        (int32_t)mem_r32(self + 0x14u));
    return true;
}

/* ========================================================================= */
/*  0x10052F74..0x10053448: CKeyBindWidget                                   */
/* ========================================================================= */
bool decomp_keybind_ctor(Cpu *cpu) {
    uint32_t self       = cpu->r[0];
    uint32_t id         = cpu->r[1];
    int32_t  x          = (int32_t)cpu->r[2];
    int32_t  y          = (int32_t)cpu->r[3];
    int32_t  w          = (int32_t)mem_r32(cpu->r[13] + 0x00u);
    int32_t  h          = (int32_t)mem_r32(cpu->r[13] + 0x04u);
    uint32_t key_slot   = mem_r32(cpu->r[13] + 0x08u);
    uint32_t label_des  = mem_r32(cpu->r[13] + 0x0Cu);
    uint8_t  selectable = mem_r8(cpu->r[13] + 0x10u);

    uint32_t sp_save = cpu->r[13];
    cpu->r[13] -= 0x1Cu;
    mem_w32(cpu->r[13] + 0x00u, (uint32_t)w);
    mem_w32(cpu->r[13] + 0x04u, (uint32_t)h);
    mem_w32(cpu->r[13] + 0x08u, 0u);
    mem_w32(cpu->r[13] + 0x0Cu, 0x1000u);
    mem_w32(cpu->r[13] + 0x10u, 0x0FFFu);
    mem_w32(cpu->r[13] + 0x14u, 1u);
    mem_w32(cpu->r[13] + 0x18u, 0u);
    cpu->r[0] = self;
    cpu->r[1] = id;
    cpu->r[2] = (uint32_t)x;
    cpu->r[3] = (uint32_t)y;
    decomp_editlabel_ctor_wstr(cpu);
    cpu->r[13] = sp_save;

    mem_w32(self, VTBL_KEYBIND);
    mem_w8(self + 0x18u, selectable);
    mem_w32(self + 0x150u, 0);
    mem_w32(self + 0x154u, key_slot);
    mem_w32(self + 0x160u, label_des);
    mem_w32(self + 0x140u, 0);
    cpu->r[0] = self;
    return true;
}

bool decomp_keybind_dtor(Cpu *cpu) {
    mem_w32(cpu->r[0], VTBL_KEYBIND);
    return decomp_editlabel_dtor(cpu);
}

bool decomp_keybind_handle_key(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    int32_t  key  = (int32_t)cpu->r[1];

    if (mem_r32(self + 0x150u) == 1u) {
        if (key == 0x2A || (key >= 0x0E && key <= 0x11) || (key >= 0x30 && key <= 0x39) || key == 0x7F) {
            mem_w32(self + 0x150u, 0);
            mem_w32(self + 0x158u, (uint32_t)key);
        } else {
            mem_w32(self + 0x150u, 0);
            mem_w32(self + 0x158u, 0);
        }
        cpu->r[0] = 1u;
        return true;
    }

    if (key == 0xA7 || key == 0x35 || key == 0xA4) {
        mem_w32(self + 0x150u, 1u);
        cpu->r[0] = 1u;
        return true;
    }
    cpu->r[0] = 0;
    return true;
}

bool decomp_keybind_draw(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t rend = cpu->r[1];

    uint32_t sp_save = cpu->r[13];
    cpu->r[13] -= 0x3Cu;
    uint32_t v_va   = cpu->r[13];
    uint32_t idx_va = v_va + 0x30u;

    write_vert4(v_va + 0x00u, -0x5000,  0x3000, 0, 0x1000);
    write_vert4(v_va + 0x10u,  0x5000,  0,      0, 0x1000);
    write_vert4(v_va + 0x20u, -0x5000, -0x3000, 0, 0x1000);
    mem_w32(idx_va + 0x00u, 0u);
    mem_w32(idx_va + 0x04u, 1u);
    mem_w32(idx_va + 0x08u, 2u);

    decomp_menu_item_draw(cpu);
    if (mem_r8(self + 0x120u) != 0) {
        cpu->r[13] = sp_save;
        return true;
    }

    uint32_t col = mem_r32(rend + 0x1D8u);
    mem_w32(self + 0x134u, col);

    int32_t ox = (int32_t)mem_r32(self + 0xECu);
    int32_t oy = (int32_t)mem_r32(self + 0xE8u);
    int32_t ow = (int32_t)mem_r32(self + 0xF0u);
    int32_t oh = (int32_t)mem_r32(self + 0xF4u);

    int32_t w_left = (ow >> 3) + (ow >> 1) + (ow >> 4);
    call_draw_text(cpu, FN_REND_DRAW_TDESC, rend, ox, oy, mem_r32(self + 0x160u),
                   col, w_left, oh, 0u, 0u, 0u);

    int32_t w2  = ow >> 1;
    int32_t w8  = ow >> 3;
    int32_t w16 = ow >> 4;
    int32_t w_right = w2 - w8 - w16;
    int32_t cx = ox + w2 + w8 + w16 + (w_right >> 1);
    int32_t cy = oy + (oh >> 1);

    mem_w8(rend + 0x288u, 0);
    mem_w32(rend + 0x1F8u, 0);
    write_identity_mat4(rend + 4u);
    gcall2(cpu, FN_REND_SET_BLEND_MASK, rend, 0xFFFFFFECu);

    if (mem_r32(self + 0x150u) == 0) {
        mem_w32(self + 0x134u, mem_r32(rend + 0x1D8u));
        uint32_t dir = mem_r32(self + 0x15Cu);
        if (dir >= 1u && dir <= 4u) {
            if (dir == 1u) {
                gcall2(cpu, FN_MAT_SET_ROT_Z, rend + 4u, 0xFFFFFC00u);
            } else if (dir == 2u) {
                gcall2(cpu, FN_MAT_SET_ROT_Z, rend + 4u, 0x400u);
            } else if (dir == 3u) {
                gcall2(cpu, FN_MAT_SET_ROT_Z, rend + 4u, 0x800u);
            } else {
                write_identity_mat4(rend + 4u);
            }
            gcall4(cpu, FN_MAT_SET_TRANSLATE, rend + 4u, (uint32_t)(cx << 12), (uint32_t)(cy << 12), 0);
            call_rend_draw_prims(cpu, rend, 0x31u, v_va, 3u, idx_va, 3u, 0);
        } else {
            call_draw_text(cpu, FN_REND_DRAW_TDESC, rend,
                           ox + w2 + w8 + w16, oy, mem_r32(self + 0x12Cu),
                           mem_r32(self + 0x134u), w_right, oh, 0u, 0u, mem_r32(self + 0x140u));
        }
    }

    cpu->r[13] = sp_save;
    return true;
}

/* ========================================================================= */
/*  0x100664AC: UI no-op                                                     */
/* ========================================================================= */
bool decomp_ui_noop_664ac(Cpu *cpu) { (void)cpu; return true; }

/* ========================================================================= */
/*  0x10066554..0x10067274: CSliderWidget                                    */
/* ========================================================================= */
bool decomp_slider_ctor(Cpu *cpu) {
    uint32_t self       = cpu->r[0];
    uint32_t id         = cpu->r[1];
    int32_t  min_fp     = (int32_t)cpu->r[2];
    int32_t  max_fp     = (int32_t)cpu->r[3];
    int32_t  step_fp    = (int32_t)mem_r32(cpu->r[13] + 0x00u);
    int32_t  x          = (int32_t)mem_r32(cpu->r[13] + 0x04u);
    int32_t  y          = (int32_t)mem_r32(cpu->r[13] + 0x08u);
    int32_t  w          = (int32_t)mem_r32(cpu->r[13] + 0x0Cu);
    int32_t  h          = (int32_t)mem_r32(cpu->r[13] + 0x10u);
    uint32_t label_des  = mem_r32(cpu->r[13] + 0x14u);
    uint32_t arg_150    = mem_r32(cpu->r[13] + 0x18u);
    uint8_t  selectable = mem_r8(cpu->r[13] + 0x1Cu);

    call_menu_item_ctor(cpu, self, id, x, y, w, h, selectable);
    mem_w32(self, VTBL_SLIDER);

    for (uint32_t off = 0x130u; off <= 0x14Cu; off += 4u) mem_w32(self + off, 0);
    mem_w32(self + 0x154u, label_des);
    mem_w32(self + 0x130u, (uint32_t)min_fp);
    mem_w32(self + 0x134u, (uint32_t)max_fp);
    mem_w32(self + 0x138u, (uint32_t)step_fp);
    mem_w32(self + 0x150u, arg_150);

    int32_t rem = (max_fp - min_fp) % step_fp;
    max_fp -= rem;
    mem_w32(self + 0x134u, (uint32_t)max_fp);

    int32_t steps_fp = fp12_div_by_fp12(max_fp - min_fp, step_fp);
    int32_t num_steps = fp12_to_int(steps_fp) + 1;
    mem_w32(self + 0x12Cu, (uint32_t)num_steps);

    int32_t bar_x0 = (x + (w / 2)) << 12;
    int32_t bar_x1 = (x + w - 4) << 12;
    mem_w32(self + 0x14Cu, (uint32_t)((bar_x1 - bar_x0) / num_steps));

    cpu->r[0] = self; cpu->r[1] = 0;
    decomp_slider_set_value(cpu);

    cpu->r[0] = self;
    return true;
}

bool decomp_slider_dtor(Cpu *cpu) {
    mem_w32(cpu->r[0], VTBL_SLIDER);
    return decomp_menu_item_dtor(cpu);
}

bool decomp_slider_translate(Cpu *cpu) { return decomp_menu_item_translate(cpu); }
bool decomp_slider_noop(Cpu *cpu)      { (void)cpu; return true; }

bool decomp_slider_handle_key(Cpu *cpu) {
    uint32_t self      = cpu->r[0];
    int32_t  key       = (int32_t)cpu->r[1];
    uint32_t is_repeat = cpu->r[2];

    if (is_repeat != 0) {
        cpu->r[0] = (key == 0x0E || key == 0x0F) ? 1u : 0u;
        return true;
    }
    if (key == 0x0E) {
        decomp_slider_dec(cpu);
        cpu->r[0] = 1u;
        return true;
    }
    if (key == 0x0F) {
        decomp_slider_inc(cpu);
        cpu->r[0] = 1u;
        return true;
    }
    cpu->r[0] = 0;
    return true;
}

bool decomp_slider_set_value(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    int32_t  val  = (int32_t)cpu->r[1];
    int32_t  step = (int32_t)mem_r32(self + 0x138u);
    int32_t  minv = (int32_t)mem_r32(self + 0x130u);
    int32_t  maxv = (int32_t)mem_r32(self + 0x134u);

    val -= val % step;
    if (val < minv) val = minv;
    if (val > maxv) val = maxv;
    mem_w32(self + 0x13Cu, (uint32_t)val);
    return true;
}

bool decomp_slider_inc(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    int32_t  nv   = (int32_t)mem_r32(self + 0x13Cu) + (int32_t)mem_r32(self + 0x138u);
    cpu->r[1] = (uint32_t)nv;
    return decomp_slider_set_value(cpu);
}

bool decomp_slider_dec(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    int32_t  nv   = (int32_t)mem_r32(self + 0x13Cu) - (int32_t)mem_r32(self + 0x138u);
    cpu->r[1] = (uint32_t)nv;
    return decomp_slider_set_value(cpu);
}

bool decomp_slider_get_value(Cpu *cpu) {
    cpu->r[0] = mem_r32(cpu->r[0] + 0x13Cu);
    return true;
}

bool decomp_slider_draw(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t rend = cpu->r[1];

    decomp_menu_item_draw(cpu);
    mem_w8(rend + 0x288u, 0);
    write_identity_mat4(rend + 4u);

    if (mem_r8(self + 0x120u) != 0) {
        mem_w8(rend + 0x288u, 1u);
        return true;
    }

    int32_t ow = (int32_t)mem_r32(self + 0xF0u);
    call_draw_text(cpu, FN_REND_DRAW_TDESC, rend,
                   (int32_t)mem_r32(self + 0xECu),
                   (int32_t)mem_r32(self + 0xE8u),
                   mem_r32(self + 0x154u), mem_r32(rend + 0x1D8u),
                   ow / 2, (int32_t)mem_r32(self + 0xF4u),
                   1u, 0u, 0u);

    int32_t fill_steps = 0x1000 + fp12_div_by_fp12(
        (int32_t)mem_r32(self + 0x13Cu) - (int32_t)mem_r32(self + 0x130u),
        (int32_t)mem_r32(self + 0x138u));

    int32_t x  = (int32_t)mem_r32(self + 0x0Cu);
    int32_t y  = (int32_t)mem_r32(self + 0x08u);
    int32_t w  = (int32_t)mem_r32(self + 0x10u);
    int32_t h  = (int32_t)mem_r32(self + 0x14u);

    int32_t x0    = (x + (w / 2)) << 12;
    int32_t x_val = x0 + fp12_mul(fill_steps, (int32_t)mem_r32(self + 0x14Cu));
    int32_t y0    = (y + 2) << 12;
    int32_t y1    = (y + h - 2) << 12;

    /* Guest stack buffers: 4 verts (0x40), quad idx (0x18), outline idx (0x14),
     * 4 vertex colors (0x10), gradient material struct (0x24) = 0xA0 bytes */
    uint32_t sp_save = cpu->r[13];
    cpu->r[13] -= 0xA0u;
    uint32_t v_va    = cpu->r[13];
    uint32_t qidx_va = v_va + 0x40u;
    uint32_t oidx_va = v_va + 0x58u;
    uint32_t col_va  = v_va + 0x6Cu;
    uint32_t mat_va  = v_va + 0x7Cu;

    write_vert4(v_va + 0x00u, x0,    y0, 0, 0x1000);
    write_vert4(v_va + 0x10u, x0,    y1, 0, 0x1000);
    write_vert4(v_va + 0x20u, x_val, y0, 0, 0x1000);
    write_vert4(v_va + 0x30u, x_val, y1, 0, 0x1000);

    static const uint32_t k_qidx[6] = { 0, 2, 1, 1, 2, 3 };
    for (uint32_t i = 0; i < 6u; i++) mem_w32(qidx_va + i * 4u, k_qidx[i]);

    bool focused = (mem_r8(self + 0xE4u) != 0);
    int32_t fade = (int32_t)mem_r32(self + 0x118u);
    uint32_t c_left  = lerp_fp12_rgb_white(0, 0, 0x8000, fade, focused);
    uint32_t c_right = lerp_fp12_rgb_white(0, 0, 0xF000, fade, focused);
    mem_w32(col_va + 0x0u, c_left);
    mem_w32(col_va + 0x4u, c_left);
    mem_w32(col_va + 0x8u, c_right);
    mem_w32(col_va + 0xCu, c_right);

    for (uint32_t i = 0; i < 9u; i++) mem_w32(mat_va + i * 4u, 0);
    mem_w32(mat_va + 0x00u, col_va);
    mem_w32(mat_va + 0x08u, 1u);
    mem_w32(mat_va + 0x0Cu, 4u);

    gcall2(cpu, FN_REND_SET_BLEND_MASK, rend, 0xFFFFFC18u);
    call_rend_draw_prims(cpu, rend, 0x31u, v_va, 4u, qidx_va, 6u, mat_va);

    static const uint32_t k_oidx[5] = { 0, 2, 3, 1, 0 };
    for (uint32_t i = 0; i < 5u; i++) mem_w32(oidx_va + i * 4u, k_oidx[i]);

    int32_t x_full = x0 + (int32_t)mem_r32(self + 0x12Cu) * (int32_t)mem_r32(self + 0x14Cu);
    mem_w32(v_va + 0x20u, (uint32_t)x_full);
    mem_w32(v_va + 0x30u, (uint32_t)x_full);

    uint32_t border_col = lerp_fp12_rgb_white(0, 0, 0xA000, fade, true);
    mem_w32(rend + 0x1D8u, border_col);
    mem_w32(rend + 0x1E0u, 1u);
    gcall2(cpu, FN_REND_SET_BLEND_MASK, rend, 0xFFFFF830u);
    call_rend_draw_prims(cpu, rend, 0x122u, v_va, 4u, oidx_va, 5u, 0);

    cpu->r[13] = sp_save;
    mem_w8(rend + 0x288u, 1u);
    return true;
}

/* ========================================================================= */
/*  0x10067278..0x1006799C: CProgressBarWidget                               */
/* ========================================================================= */
bool decomp_ui_progbar_ctor(Cpu *cpu) {
    uint32_t self   = cpu->r[0];
    uint32_t id     = cpu->r[1];
    int32_t  max_fp = (int32_t)cpu->r[2];
    int32_t  x      = (int32_t)cpu->r[3];
    int32_t  y      = (int32_t)mem_r32(cpu->r[13] + 0x0u);
    uint32_t color  = mem_r32(cpu->r[13] + 0x4u);

    call_menu_item_ctor(cpu, self, id, x, y, 0, 0, 0);
    mem_w32(self, VTBL_PROGBAR);

    mem_w32(self + 0x244u, 0);
    mem_w32(self + 0x248u, 0);
    mem_w32(self + 0x24Cu, (uint32_t)max_fp);
    mem_w32(self + 0x254u, color);

    int32_t w_fp = (int32_t)mem_r32(self + 0x10u) << 12;
    mem_w32(self + 0x250u, (uint32_t)fp12_div_by_fp12(w_fp, max_fp));
    mem_w32(self + 0x244u, 0);
    mem_w32(self + 0x248u, 0);

    write_vert4(self + 0x12Cu, 0,       0,       0, 0x1000);
    write_vert4(self + 0x13Cu, 0x1000,  0x0400,  0, 0x1000);
    write_vert4(self + 0x14Cu, 0x1000, -0x0400,  0, 0x1000);
    write_vert4(self + 0x15Cu, 0x8000,  0x0400,  0, 0x1000);
    write_vert4(self + 0x16Cu, 0x8000, -0x0400,  0, 0x1000);
    write_vert4(self + 0x17Cu, 0x8600,  0x0800,  0, 0x1000);
    write_vert4(self + 0x18Cu, 0x8600, -0x0800,  0, 0x1000);
    write_vert4(self + 0x19Cu, 0x9000,  0,       0, 0x1000);

    static const uint32_t k_lines[16] = { 0,1, 0,2, 1,3, 2,4, 3,5, 4,6, 5,7, 6,7 };
    static const uint32_t k_tris[18]  = { 0,1,2, 1,3,2, 3,4,2, 3,5,4, 5,6,4, 5,7,6 };
    for (uint32_t i = 0; i < 16u; i++) mem_w32(self + 0x1ACu + i * 4u, k_lines[i]);
    for (uint32_t i = 0; i < 18u; i++) mem_w32(self + 0x1ECu + i * 4u, k_tris[i]);

    mem_w32(self + 0x234u, self + 0x1CCu);
    mem_w32(self + 0x238u, self + 0x210u);
    mem_w32(self + 0x23Cu, self + 0x1ACu);
    mem_w32(self + 0x240u, self + 0x1ECu);

    cpu->r[0] = self;
    return true;
}

bool decomp_ui_progbar_dtor(Cpu *cpu) {
    mem_w32(cpu->r[0], VTBL_PROGBAR);
    return decomp_menu_item_dtor(cpu);
}

bool decomp_ui_progbar_update(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    decomp_menu_item_update(cpu);

    if (mem_r8(self + 0x120u) != 0) {
        mem_w32(self + 0x248u, 0);
        return true;
    }
    if (mem_r32(self + 0x258u) != 0) {
        int32_t cur = (int32_t)mem_r32(self + 0x248u);
        int32_t tgt = (int32_t)mem_r32(self + 0x244u);
        if (cur < tgt) {
            int32_t step = (int32_t)mem_r32(self + 0x24Cu) / 32;
            mem_w32(self + 0x248u, (uint32_t)(cur + step));
        } else {
            mem_w32(self + 0x248u, (uint32_t)tgt);
        }
    }
    return true;
}

bool decomp_ui_progbar_get_ratio(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    int32_t  cur  = (int32_t)mem_r32(self + 0x248u);
    int32_t  tgt  = (int32_t)mem_r32(self + 0x244u);
    cpu->r[0] = (uint32_t)fp12_div_by_fp12(cur, tgt);
    return true;
}

bool decomp_ui_progbar_set_value(Cpu *cpu) {
    mem_w32(cpu->r[0] + 0x244u, cpu->r[1]);
    return true;
}

bool decomp_ui_progbar_start_enter(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    decomp_menu_item_start_enter_anim(cpu);
    mem_w32(self + 0x258u, 0);
    return true;
}

bool decomp_ui_progbar_draw(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t rend = cpu->r[1];

    mem_w8(rend + 0x288u, 0);

    uint32_t sp_save = cpu->r[13];
    cpu->r[13] -= 0x40u;
    uint32_t mat_va = cpu->r[13];
    write_identity_mat4(mat_va);

    int32_t scale = 16 * (int32_t)mem_r32(self + 0xF8u);
    gcall2(cpu, FN_MAT_SET_SCALE_UNIFORM, mat_va, (uint32_t)scale);
    mem_w32(mat_va + 0x0Cu, mem_r32(self + 0x0Cu) << 12);
    mem_w32(mat_va + 0x1Cu, (uint32_t)(((int32_t)mem_r32(self + 0x08u) + 5) << 12));
    for (uint32_t i = 0; i < 16u; i++) mem_w32(rend + 4u + i * 4u, mem_r32(mat_va + i * 4u));
    cpu->r[13] = sp_save;

    mem_w8(rend + 0x200u, 0);

    if (mem_r32(self + 0x258u) != 0) {
        int32_t bar_len = fp12_div_by_fp12((int32_t)mem_r32(self + 0x248u) * 7,
                                           (int32_t)mem_r32(self + 0x24Cu));
        gcall2(cpu, FN_REND_SET_BLEND_MASK, rend, 0xFFFFFFFEu);
        mem_w32(self + 0x15Cu, (uint32_t)(bar_len + 0x1000));
        mem_w32(self + 0x16Cu, (uint32_t)(bar_len + 0x1000));
        mem_w32(self + 0x17Cu, (uint32_t)(bar_len + 0x1600));
        mem_w32(self + 0x18Cu, (uint32_t)(bar_len + 0x1600));
        mem_w32(self + 0x19Cu, (uint32_t)(bar_len + 0x2000));

        gcall3(cpu, FN_REND_UPLOAD_VERTS, rend, self + 0x12Cu, 8u);
        mem_w32(rend + 0x1D8u, 0x888u);
        mem_w32(rend + 0x1E0u, 1u);
        call_rend_draw_prims(cpu, rend, 0x121u, 0, 8u, self + 0x1ACu, 0x10u, 0);

        gcall2(cpu, FN_REND_SET_BLEND_MASK, rend, 0xFFFFFFFFu);
        mem_w32(rend + 0x1D8u, mem_r32(self + 0x254u));
        mem_w32(rend + 0x1E0u, 1u);
        call_rend_draw_prims(cpu, rend, 0x31u, 0, 8u, self + 0x1ECu, 0x12u, 0);

        gcall1(cpu, FN_REND_FLUSH_STATE, rend);
    }

    gcall2(cpu, FN_REND_SET_BLEND_MASK, rend, 0u);
    mem_w32(self + 0x15Cu, 0x8000u);
    mem_w32(self + 0x16Cu, 0x8000u);
    mem_w32(self + 0x17Cu, 0x8600u);
    mem_w32(self + 0x18Cu, 0x8600u);
    mem_w32(self + 0x19Cu, 0x9000u);

    mem_w32(rend + 0x1D8u, 0x777u);
    mem_w32(rend + 0x1E0u, 1u);
    call_rend_draw_prims(cpu, rend, 0x121u, self + 0x12Cu, 8u, self + 0x1ACu, 0x10u, 0);
    mem_w8(rend + 0x288u, 1u);
    return true;
}

/* ========================================================================= */
/*  0x100679A0..0x10067B8B: CLabelWidget                                     */
/* ========================================================================= */
bool decomp_label_ctor1(Cpu *cpu) {
    uint32_t self     = cpu->r[0];
    int32_t  x        = (int32_t)cpu->r[1];
    int32_t  y        = (int32_t)cpu->r[2];
    int32_t  w        = (int32_t)cpu->r[3];
    int32_t  h        = (int32_t)mem_r32(cpu->r[13] + 0x00u);
    uint32_t text_des = mem_r32(cpu->r[13] + 0x04u);
    uint32_t arg_130  = mem_r32(cpu->r[13] + 0x08u);
    uint32_t color    = mem_r32(cpu->r[13] + 0x0Cu);
    uint32_t align    = mem_r32(cpu->r[13] + 0x10u);
    uint32_t arg_13c  = mem_r32(cpu->r[13] + 0x14u);

    call_menu_item_ctor(cpu, self, 0, x, y, w, h, 0);
    mem_w32(self, VTBL_LABEL);
    mem_w32(self + 0x130u, arg_130);
    mem_w32(self + 0x140u, 0);
    mem_w32(self + 0x134u, color);
    mem_w32(self + 0x12Cu, text_des);
    mem_w32(self + 0x138u, align);
    mem_w32(self + 0x13Cu, arg_13c);

    cpu->r[0] = self;
    return true;
}

bool decomp_label_ctor2(Cpu *cpu) { return decomp_label_ctor1(cpu); }

bool decomp_label_dtor(Cpu *cpu) {
    mem_w32(cpu->r[0], VTBL_LABEL);
    return decomp_menu_item_dtor(cpu);
}

bool decomp_label_draw(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t rend = cpu->r[1];

    if (mem_r8(self + 0x120u) != 0) {
        int32_t half_h = ((int32_t)mem_r32(self + 0x14u) >> 1) << 12;
        uint32_t s28 = mem_r32(self + 0x28u);
        uint32_t s38 = mem_r32(self + 0x38u);
        uint32_t s48 = mem_r32(self + 0x48u);
        uint32_t s58 = mem_r32(self + 0x58u);
        mem_w32(self + 0x28u, (uint32_t)((int32_t)s28 + half_h));
        mem_w32(self + 0x38u, (uint32_t)((int32_t)s38 + half_h));
        mem_w32(self + 0x48u, (uint32_t)((int32_t)s48 - half_h));
        mem_w32(self + 0x58u, (uint32_t)((int32_t)s58 - half_h));
        bool ok = decomp_menu_item_draw(cpu);
        mem_w32(self + 0x28u, s28);
        mem_w32(self + 0x38u, s38);
        mem_w32(self + 0x48u, s48);
        mem_w32(self + 0x58u, s58);
        return ok;
    }

    call_draw_text(cpu, FN_REND_DRAW_TDESC, rend,
                   (int32_t)mem_r32(self + 0xECu),
                   (int32_t)mem_r32(self + 0xE8u),
                   mem_r32(self + 0x12Cu), mem_r32(self + 0x134u),
                   (int32_t)mem_r32(self + 0xF0u),
                   (int32_t)mem_r32(self + 0xF4u),
                   mem_r32(self + 0x138u), mem_r32(self + 0x13Cu),
                   mem_r32(self + 0x140u));
    return true;
}

bool decomp_label_update(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    mem_w32(self + 0x140u, mem_r32(self + 0x140u) + 1u);
    return decomp_menu_item_update(cpu);
}

/* ========================================================================= */
/*  0x10067B8C..0x10067EF3: CEditableLabelWidget                             */
/* ========================================================================= */
static void call_label_ctor1(Cpu *cpu, uint32_t self, int32_t x, int32_t y,
                             int32_t w, int32_t h, uint32_t text_des,
                             uint32_t arg_130, uint32_t color, uint32_t align, uint32_t arg_13c) {
    uint32_t sp_save = cpu->r[13];
    cpu->r[13] -= 0x18u;
    mem_w32(cpu->r[13] + 0x00u, (uint32_t)h);
    mem_w32(cpu->r[13] + 0x04u, text_des);
    mem_w32(cpu->r[13] + 0x08u, arg_130);
    mem_w32(cpu->r[13] + 0x0Cu, color);
    mem_w32(cpu->r[13] + 0x10u, align);
    mem_w32(cpu->r[13] + 0x14u, arg_13c);
    cpu->r[0] = self;
    cpu->r[1] = (uint32_t)x;
    cpu->r[2] = (uint32_t)y;
    cpu->r[3] = (uint32_t)w;
    decomp_label_ctor1(cpu);
    cpu->r[13] = sp_save;
}

bool decomp_editlabel_ctor_des(Cpu *cpu) {
    uint32_t self    = cpu->r[0];
    uint32_t id      = cpu->r[1];
    int32_t  x       = (int32_t)cpu->r[2];
    int32_t  y       = (int32_t)cpu->r[3];
    int32_t  w       = (int32_t)mem_r32(cpu->r[13] + 0x00u);
    int32_t  h       = (int32_t)mem_r32(cpu->r[13] + 0x04u);
    uint32_t src_des = mem_r32(cpu->r[13] + 0x08u);
    uint32_t arg_130 = mem_r32(cpu->r[13] + 0x0Cu);
    uint32_t color   = mem_r32(cpu->r[13] + 0x10u);
    uint32_t align   = mem_r32(cpu->r[13] + 0x14u);
    uint32_t arg_13c = mem_r32(cpu->r[13] + 0x18u);

    call_label_ctor1(cpu, self, x, y, w, h, 0, arg_130, color, align, arg_13c);
    mem_w32(self, VTBL_EDITLABEL);
    mem_w32(self + 0x1Cu, id);
    mem_w32(self + 0x14Cu, 0);
    mem_w8(self + 0x144u, 0);
    mem_w32(self + 0x148u, 0);
    if (src_des != 0) {
        cpu->r[0] = self; cpu->r[1] = src_des;
        decomp_editlabel_set_des(cpu);
    }
    cpu->r[0] = self;
    return true;
}

bool decomp_editlabel_ctor_wstr(Cpu *cpu) {
    uint32_t self     = cpu->r[0];
    uint32_t id       = cpu->r[1];
    int32_t  x        = (int32_t)cpu->r[2];
    int32_t  y        = (int32_t)cpu->r[3];
    int32_t  w        = (int32_t)mem_r32(cpu->r[13] + 0x00u);
    int32_t  h        = (int32_t)mem_r32(cpu->r[13] + 0x04u);
    uint32_t src_wstr = mem_r32(cpu->r[13] + 0x08u);
    uint32_t arg_130  = mem_r32(cpu->r[13] + 0x0Cu);
    uint32_t color    = mem_r32(cpu->r[13] + 0x10u);
    uint32_t align    = mem_r32(cpu->r[13] + 0x14u);
    uint32_t arg_13c  = mem_r32(cpu->r[13] + 0x18u);

    call_label_ctor1(cpu, self, x, y, w, h, 0, arg_130, color, align, arg_13c);
    mem_w32(self, VTBL_EDITLABEL);
    mem_w32(self + 0x1Cu, id);
    mem_w32(self + 0x14Cu, 0);
    if (src_wstr != 0) {
        cpu->r[0] = self; cpu->r[1] = src_wstr;
        decomp_editlabel_set_wstr(cpu);
    }
    cpu->r[0] = self;
    return true;
}

bool decomp_editlabel_dtor(Cpu *cpu) {
    uint32_t self  = cpu->r[0];
    uint32_t flags = cpu->r[1];
    mem_w32(self, VTBL_EDITLABEL);

    uint32_t buf = mem_r32(self + 0x14Cu);
    if (buf != 0) {
        gcall1(cpu, IMP_BUILTIN_DELETE, buf);
        mem_w32(self + 0x14Cu, 0);
    }
    uint32_t mask_buf = mem_r32(self + 0x148u);
    if (mask_buf != 0) {
        gcall1(cpu, IMP_BUILTIN_DELETE, mask_buf);
        mem_w32(self + 0x148u, 0);
    }

    cpu->r[0] = self; cpu->r[1] = flags;
    return decomp_label_dtor(cpu);
}

static void editlabel_rebuild_mask_buf(Cpu *cpu, uint32_t self, bool check_src_null) {
    uint32_t mask_buf = mem_r32(self + 0x148u);
    if (mask_buf != 0) {
        gcall1(cpu, IMP_BUILTIN_DELETE, mask_buf);
        mem_w32(self + 0x148u, 0);
    }
    if (mem_r8(self + 0x144u) != 0) {
        uint32_t src = mem_r32(self + 0x14Cu);
        if (check_src_null && src == 0) return;
        uint32_t copy = gcall1(cpu, IMP_TDESC16_ALLOC, src);
        mem_w32(self + 0x148u, copy);
        uint32_t sp_save = cpu->r[13];
        cpu->r[13] -= 0x0Cu;
        uint32_t tptr_va = cpu->r[13];
        gcall2(cpu, IMP_HBUFC16_DES, tptr_va, copy);
        gcall2(cpu, IMP_TDES16_FILL, tptr_va, 0x2Au);
        cpu->r[13] = sp_save;
        mem_w32(self + 0x12Cu, mem_r32(self + 0x148u));
    }
}

bool decomp_editlabel_set_mask(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    mem_w8(self + 0x144u, (uint8_t)cpu->r[1]);
    editlabel_rebuild_mask_buf(cpu, self, true);
    return true;
}

bool decomp_editlabel_refresh_mask(Cpu *cpu) {
    editlabel_rebuild_mask_buf(cpu, cpu->r[0], false);
    return true;
}

bool decomp_editlabel_set_des_nonempty(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t des  = cpu->r[1];
    if ((mem_r32(des) & 0x0FFFFFFFu) == 0) return true;

    uint32_t old = mem_r32(self + 0x14Cu);
    if (old != 0) gcall1(cpu, IMP_BUILTIN_DELETE, old);
    uint32_t copy = gcall1(cpu, IMP_TDESC16_ALLOC, des);
    mem_w32(self + 0x14Cu, copy);
    mem_w32(self + 0x12Cu, copy);
    editlabel_rebuild_mask_buf(cpu, self, false);
    return true;
}

bool decomp_editlabel_set_des(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t des  = cpu->r[1];
    if (des == 0) return true;

    uint32_t old = mem_r32(self + 0x14Cu);
    if (old != 0) gcall1(cpu, IMP_BUILTIN_DELETE, old);
    uint32_t copy = gcall1(cpu, IMP_TDESC16_ALLOC, des);
    mem_w32(self + 0x14Cu, copy);
    mem_w32(self + 0x12Cu, copy);
    editlabel_rebuild_mask_buf(cpu, self, false);
    return true;
}

bool decomp_editlabel_set_wstr(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t wstr = cpu->r[1];

    uint32_t old = mem_r32(self + 0x14Cu);
    if (old != 0) gcall1(cpu, IMP_BUILTIN_DELETE, old);

    uint32_t len = 1u;
    if (mem_r16(wstr) != 0) {
        while (mem_r16(wstr + len * 2u) != 0) len++;
        len++;
    }
    uint32_t hbuf = gcall1(cpu, IMP_HBUFC16_NEW, len);
    mem_w32(self + 0x14Cu, hbuf);
    gcall2(cpu, IMP_HBUFC16_ASSIGN_WSTR, hbuf, wstr);
    mem_w32(self + 0x12Cu, mem_r32(self + 0x14Cu));
    editlabel_rebuild_mask_buf(cpu, self, false);
    return true;
}

/* ========================================================================= */
/*  0x10067EF4..0x10068057 + 0x10094B04: CAsciiLabelWidget                   */
/* ========================================================================= */
bool decomp_asciilabel_ctor(Cpu *cpu) {
    uint32_t self    = cpu->r[0];
    uint32_t id      = cpu->r[1];
    int32_t  x       = (int32_t)cpu->r[2];
    int32_t  y       = (int32_t)cpu->r[3];
    uint32_t src_str = mem_r32(cpu->r[13] + 0x0u);
    uint32_t arg_130 = mem_r32(cpu->r[13] + 0x4u);
    uint32_t color   = mem_r32(cpu->r[13] + 0x8u);
    uint32_t arg_144 = mem_r32(cpu->r[13] + 0xCu);

    call_label_ctor1(cpu, self, x, y, 0, 0, 0, arg_130, color, 1u, 0u);
    mem_w32(self, VTBL_ASCIILABEL_BASE);
    mem_w32(self + 0x144u, arg_144);
    mem_w32(self + 0x148u, src_str);
    mem_w32(self, VTBL_ASCIILABEL);
    mem_w32(self + 0x1Cu, id);
    mem_w32(self + 0x14Cu, 0);
    if (src_str != 0) {
        cpu->r[0] = self; cpu->r[1] = src_str;
        decomp_asciilabel_set_str(cpu);
    }
    cpu->r[0] = self;
    return true;
}

bool decomp_asciilabel_dtor(Cpu *cpu) {
    uint32_t self  = cpu->r[0];
    uint32_t flags = cpu->r[1];
    mem_w32(self, VTBL_ASCIILABEL);

    uint32_t buf = mem_r32(self + 0x14Cu);
    if (buf != 0) gcall1(cpu, IMP_BUILTIN_VEC_DELETE, buf);

    mem_w32(self, VTBL_ASCIILABEL_BASE);
    cpu->r[0] = self; cpu->r[1] = flags;
    return decomp_label_dtor(cpu);
}

bool decomp_asciilabel_set_str(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t src  = cpu->r[1];

    uint32_t old = mem_r32(self + 0x14Cu);
    if (old != 0) gcall1(cpu, IMP_BUILTIN_VEC_DELETE, old);

    uint32_t len = 1u;
    if (mem_r8(src) != 0) {
        while (mem_r8(src + len) != 0) len++;
        len++;
    }
    uint32_t dst = gcall1(cpu, IMP_BUILTIN_VEC_NEW, len);
    mem_w32(self + 0x14Cu, dst);
    for (uint32_t i = 0; i < len; i++) {
        mem_w8(dst + i, mem_r8(src + i));
    }
    mem_w32(self + 0x148u, mem_r32(self + 0x14Cu));
    return true;
}

bool decomp_asciilabel_base_dtor(Cpu *cpu) {
    mem_w32(cpu->r[0], VTBL_ASCIILABEL_BASE);
    return decomp_label_dtor(cpu);
}

/* ========================================================================= */
/*  0x10068058: CSpriteLabelWidget::Draw(CRenderer *rend)                    */
/* ========================================================================= */
bool decomp_spritelabel_draw(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t rend = cpu->r[1];

    decomp_menu_item_draw(cpu);
    if (mem_r8(self + 0x120u) != 0) return true;

    int32_t v0_x = (int32_t)mem_r32(self + 0x24u);
    int32_t v1_x = (int32_t)mem_r32(self + 0x34u);
    int32_t x0   = fp12_to_int(v0_x);
    int32_t w    = fp12_to_int(v1_x - v0_x);

    call_draw_text(cpu, FN_REND_DRAW_TDESC, rend,
                   x0, (int32_t)mem_r32(self + 0xE8u),
                   mem_r32(self + 0x12Cu), mem_r32(self + 0x134u),
                   w, (int32_t)mem_r32(self + 0xF4u),
                   mem_r32(self + 0x138u), 0u, mem_r32(self + 0x140u));

    uint32_t spr_arr = mem_r32(self + 0x150u);
    if (spr_arr != 0 && mem_r8(self + 0x159u) != 0) {
        uint32_t spr = mem_r32(spr_arr + mem_r32(self + 0x15Cu) * 4u);
        int32_t  sw  = (int32_t)mem_r32(spr + 0x1Cu);
        int32_t  sh  = (int32_t)mem_r32(spr + 0x20u);
        int32_t  sx  = x0 + (sw >> 1);
        int32_t  sy  = (int32_t)mem_r32(self + 0xE8u) + (int32_t)mem_r32(self + 0xF4u) + (sh >> 1) + 2;

        uint32_t sp_save = cpu->r[13];
        cpu->r[13] -= 0x0Cu;
        mem_w32(cpu->r[13] + 0x0u, 0xFFFFFFFFu);
        mem_w32(cpu->r[13] + 0x4u, 0xFFFFFFFFu);
        mem_w32(cpu->r[13] + 0x8u, 0xFFFFFFFFu);
        cpu->r[0] = rend;
        cpu->r[1] = (uint32_t)sx;
        cpu->r[2] = (uint32_t)sy;
        cpu->r[3] = spr;
        recomp_call(cpu, FN_REND_DRAW_SPRITE);
        cpu->r[13] = sp_save;
    }
    return true;
}
