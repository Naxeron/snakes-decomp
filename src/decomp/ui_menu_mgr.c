/*
 * Clean-room C decompilation of Snakes (6r45_1.app) UI Menu Manager,
 * Base CMenuItem, CMenuDummyItem, CMenuSpacer & CMenuPage
 * (0x1004FC5C..0x10052F73, 0x1005344C, 0x100664B8 + 5 MI thunks & 0x100954FC).
 */
#include "ui.h"
#include "../runtime/mem.h"
#include "../renderer/gl_renderer.h"
#include <math.h>
#include <string.h>

extern void recomp_call(Cpu *cpu, uint32_t addr);

/* ================= Imported Symbian Stubs ================= */
#define IMP_CBASE_CTOR                  0x10092D4Cu
#define IMP_BUILTIN_VEC_DELETE          0x10092D5Cu
#define IMP_CBASE_DTOR                  0x10092D6Cu
#define IMP_CBASE_NEW                   0x10092DECu
#define IMP_CLEANUP_POP                 0x10092E5Cu
#define IMP_USER_TICK_COUNT             0x10092E8Cu
#define IMP_CBASE_NEW_L                 0x1009317Cu
#define IMP_CLEANUP_PUSH_L              0x1009318Cu

/* ================= Internal Guest Call Targets ================= */
#define FN_REND_SET_BLEND_MASK          0x1002D0E8u
#define FN_REND_UPLOAD_VERTS            0x1002D12Cu
#define FN_REND_FLUSH_STATE             0x1002D504u
#define FN_REND_DRAW_PRIMS              0x10030620u
#define FN_LIST_CTOR                    0x1004A108u
#define FN_LIST_APPEND                  0x1004A194u
#define FN_CREATE_MENUS_L               0x10053460u
#define FN_LOC_INSTANCE                 0x1008D4C8u
#define FN_UI_TIMER_CONSTRUCT_L         0x1008E93Cu

/* ================= Guest Vtables & Rodata ================= */
#define VTBL_MENU_ITEM                  0x1009B34Cu
#define VTBL_MENU_SYS_MAIN              0x1009B5FCu
#define VTBL_MENU_SYS_IFACE             0x1009B608u
#define VTBL_MENU_SYS_IFACE_BASE        0x1009B7C8u
#define VTBL_MENU_SPACER                0x1009BF48u
#define VTBL_MENU_PAGE                  0x1009C038u
#define VTBL_UI_TIMER                   0x1009C234u
#define VTBL_MENU_DUMMY                 0x1009C494u

#define RO_MENU_ITEM_BG_IDX             0x10099660u
#define RO_MENU_ITEM_WING1_IDX          0x100996D8u
#define RO_MENU_ITEM_WING2_IDX          0x100996F0u

/* ================= Small Call Helpers ================= */
static inline uint32_t gcall0(Cpu *cpu, uint32_t fn) {
    recomp_call(cpu, fn);
    return cpu->r[0];
}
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
static inline uint32_t vcall0(Cpu *cpu, uint32_t obj, uint32_t voff) {
    uint32_t fn = mem_r32(mem_r32(obj) + voff);
    return gcall1(cpu, fn, obj);
}
static inline uint32_t vcall1(Cpu *cpu, uint32_t obj, uint32_t voff, uint32_t a1) {
    uint32_t fn = mem_r32(mem_r32(obj) + voff);
    return gcall2(cpu, fn, obj, a1);
}
static inline uint32_t vcall2(Cpu *cpu, uint32_t obj, uint32_t voff, uint32_t a1, uint32_t a2) {
    uint32_t fn = mem_r32(mem_r32(obj) + voff);
    return gcall3(cpu, fn, obj, a1, a2);
}

static inline int32_t fp12_mul(int32_t a, int32_t b) {
    return (int32_t)(((int64_t)a * (int64_t)b) >> 12);
}

static inline int32_t fp12_to_int(int32_t v) {
    if (v < 0) return ((v - 1) >> 12) + 1;
    return v >> 12;
}

static inline int32_t fp12_div_by_frames(int32_t val, int32_t frames) {
    int32_t inv = (int32_t)0x40000000 / (frames << 12);
    return (int32_t)(((int64_t)val * (int64_t)inv) >> 18);
}

static inline void write_vert4(uint32_t va, int32_t x, int32_t y, int32_t z, int32_t w) {
    mem_w32(va + 0x0u, (uint32_t)x);
    mem_w32(va + 0x4u, (uint32_t)y);
    mem_w32(va + 0x8u, (uint32_t)z);
    mem_w32(va + 0xCu, (uint32_t)w);
}

static void menu_item_build_box_verts(uint32_t item) {
    int32_t y = (int32_t)mem_r32(item + 0x08u);
    int32_t x = (int32_t)mem_r32(item + 0x0Cu);
    int32_t w = (int32_t)mem_r32(item + 0x10u);
    int32_t h = (int32_t)mem_r32(item + 0x14u);

    write_vert4(item + 0x24u, x << 12,       y << 12,       0, 0x1000);
    write_vert4(item + 0x34u, (x + w) << 12, y << 12,       0, 0x1000);
    write_vert4(item + 0x44u, x << 12,       (y + h) << 12, 0, 0x1000);
    write_vert4(item + 0x54u, (x + w) << 12, (y + h) << 12, 0, 0x1000);
}

static void menu_item_build_all_verts(uint32_t item) {
    menu_item_build_box_verts(item);

    int32_t y = (int32_t)mem_r32(item + 0x08u);
    int32_t x = (int32_t)mem_r32(item + 0x0Cu);
    int32_t w = (int32_t)mem_r32(item + 0x10u);
    int32_t h = (int32_t)mem_r32(item + 0x14u);

    int32_t mid_y = (h >> 1) + y;
    int32_t y_top = (mid_y - 2) << 12;
    int32_t y_bot = (mid_y + 2) << 12;
    int32_t x_left  = (x - 6) << 12;
    int32_t x_right = (x + w + 6) << 12;

    write_vert4(item + 0x84u, x_left,    y_top, 0, 0x1000);
    write_vert4(item + 0x94u, x_left,    y_bot, 0, 0x1000);
    write_vert4(item + 0xA4u, x_right,   y_top, 0, 0x1000);
    write_vert4(item + 0xB4u, x_right,   y_bot, 0, 0x1000);
    write_vert4(item + 0x64u, 0,         y_top, 0, 0x1000);
    write_vert4(item + 0x74u, 0,         y_bot, 0, 0x1000);
    write_vert4(item + 0xC4u, 0xAF000,   y_top, 0, 0x1000);
    write_vert4(item + 0xD4u, 0xAF000,   y_bot, 0, 0x1000);
}

void menu_item_build_all_verts_fp(uint32_t item, int32_t y_fp, int32_t h_fp) {
    int32_t x = (int32_t)mem_r32(item + 0x0Cu);
    int32_t w = (int32_t)mem_r32(item + 0x10u);

    write_vert4(item + 0x24u, x << 12,       y_fp,        0, 0x1000);
    write_vert4(item + 0x34u, (x + w) << 12, y_fp,        0, 0x1000);
    write_vert4(item + 0x44u, x << 12,       y_fp + h_fp, 0, 0x1000);
    write_vert4(item + 0x54u, (x + w) << 12, y_fp + h_fp, 0, 0x1000);

    int32_t mid_y_fp = y_fp + (h_fp >> 1);
    int32_t y_top    = mid_y_fp - (2 << 12);
    int32_t y_bot    = mid_y_fp + (2 << 12);
    int32_t x_left   = (x - 6) << 12;
    int32_t x_right  = (x + w + 6) << 12;

    write_vert4(item + 0x84u, x_left,    y_top, 0, 0x1000);
    write_vert4(item + 0x94u, x_left,    y_bot, 0, 0x1000);
    write_vert4(item + 0xA4u, x_right,   y_top, 0, 0x1000);
    write_vert4(item + 0xB4u, x_right,   y_bot, 0, 0x1000);
    write_vert4(item + 0x64u, 0,         y_top, 0, 0x1000);
    write_vert4(item + 0x74u, 0,         y_bot, 0, 0x1000);
    write_vert4(item + 0xC4u, 0xAF000,   y_top, 0, 0x1000);
    write_vert4(item + 0xD4u, 0xAF000,   y_bot, 0, 0x1000);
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

static inline bool item_is_selectable(uint32_t item) {
    return mem_r8(item + 0x18u) != 0 && mem_r8(item + 0x19u) != 0;
}

/* ========================================================================= */
/*  0x1004FC5C: CMenuSystem::CMenuSystem(observer, engine)                   */
/* ========================================================================= */
bool decomp_menu_sys_ctor(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t obs  = cpu->r[1];
    uint32_t eng  = cpu->r[2];

    gcall1(cpu, IMP_CBASE_CTOR, self);
    mem_w32(self + 0x08u, VTBL_MENU_SYS_IFACE_BASE);
    mem_w32(self + 0x08u, VTBL_MENU_SYS_IFACE);
    mem_w32(self + 0x00u, VTBL_MENU_SYS_MAIN);

    call_menu_item_ctor(cpu, self + 0x2Cu,  0, 0, 0, 0, 0, 0);
    call_menu_item_ctor(cpu, self + 0x158u, 1, 0, 0, 0, 0, 0);

    mem_w32(self + 0x28Cu, gcall0(cpu, FN_LOC_INSTANCE));
    mem_w32(self + 0x1Cu, obs);
    mem_w32(self + 0x28u, eng);

    uint32_t timer = gcall1(cpu, IMP_CBASE_NEW_L, 0x10u);
    if (timer != 0) {
        gcall1(cpu, IMP_CBASE_CTOR, timer);
        mem_w32(timer, VTBL_UI_TIMER);
    }
    gcall1(cpu, IMP_CLEANUP_PUSH_L, timer);
    gcall1(cpu, FN_UI_TIMER_CONSTRUCT_L, timer);
    gcall0(cpu, IMP_CLEANUP_POP);
    mem_w32(self + 0x284u, timer);

    uint32_t stack = gcall1(cpu, IMP_CBASE_NEW, 0x0Cu);
    if (stack != 0) stack = gcall1(cpu, FN_LIST_CTOR, stack);
    mem_w32(self + 0x10u, stack);
    mem_w32(self + 0x0Cu, 0);

    gcall1(cpu, FN_CREATE_MENUS_L, self);

    mem_w8(self + 0x290u, 0);
    mem_w32(self + 0x294u, 0xFFFFFFFFu);
    mem_w32(self + 0x298u, 0);
    mem_w32(self + 0x20u, 0);
    mem_w32(self + 0x14u, 0);
    mem_w8(self + 0x290u, 0);

    cpu->r[0] = self;
    return true;
}

/* ========================================================================= */
/*  0x1004FD80: CMenuSystem::~CMenuSystem(int flags)                         */
/* ========================================================================= */
bool decomp_menu_sys_dtor(Cpu *cpu) {
    uint32_t self  = cpu->r[0];
    uint32_t flags = cpu->r[1];

    mem_w32(self + 0x08u, VTBL_MENU_SYS_IFACE);
    mem_w32(self + 0x00u, VTBL_MENU_SYS_MAIN);

    cpu->r[0] = self; cpu->r[1] = 0;
    decomp_menu_sys_clear_stack(cpu);

    cpu->r[0] = self;
    decomp_menu_sys_destroy_all_pages(cpu);

    uint32_t stack = mem_r32(self + 0x10u);
    if (stack != 0) vcall1(cpu, stack, 8u, 3u);
    mem_w32(self + 0x10u, 0);

    uint32_t timer = mem_r32(self + 0x284u);
    if (timer != 0) vcall1(cpu, timer, 8u, 3u);
    mem_w32(self + 0x284u, 0);

    mem_w32(self + 0x18u, 0);
    mem_w32(self + 0x1Cu, 0);
    mem_w32(self + 0x20u, 0);

    cpu->r[0] = self + 0x158u; cpu->r[1] = 2u;
    decomp_menu_item_dtor(cpu);

    cpu->r[0] = self + 0x2Cu; cpu->r[1] = 2u;
    decomp_menu_item_dtor(cpu);

    gcall2(cpu, IMP_CBASE_DTOR, self, flags);
    return true;
}

/* ========================================================================= */
/*  0x1004FE38: CMenuSystem::Update()                                        */
/* ========================================================================= */
bool decomp_menu_sys_update(Cpu *cpu) {
    uint32_t self = cpu->r[0];

    mem_w32(self + 0x288u, mem_r32(self + 0x288u) + 1u);

    if (mem_r8(self + 0x290u) != 0) {
        int32_t diff = (int32_t)(gcall0(cpu, IMP_USER_TICK_COUNT) - mem_r32(self + 0x298u));
        if (diff > 0x30) {
            cpu->r[0] = self;
            cpu->r[1] = mem_r32(self + 0x294u);
            cpu->r[2] = 1u;
            cpu->r[3] = 1u;
            decomp_menu_sys_handle_key(cpu);
            mem_w32(self + 0x298u, mem_r32(self + 0x298u) + 8u);
            vcall0(cpu, mem_r32(self + 0x1Cu), 0x1Cu);
        } else if (diff == 0x18) {
            cpu->r[0] = self;
            cpu->r[1] = mem_r32(self + 0x294u);
            cpu->r[2] = 1u;
            cpu->r[3] = 1u;
            decomp_menu_sys_handle_key(cpu);
            vcall0(cpu, mem_r32(self + 0x1Cu), 0x1Cu);
        }
    }

    uint32_t page = 0;
    uint32_t exiting = mem_r32(self + 0x14u);
    if (exiting != 0) {
        vcall0(cpu, exiting, 0x44u);
        exiting = mem_r32(self + 0x14u);
        if (exiting == 0) return true;
        if (mem_r8(exiting + 0x120u) != 0) return true;

        mem_w32(self + 0x14u, 0);
        uint32_t top_node = mem_r32(mem_r32(self + 0x10u) + 4u);
        if (top_node == 0) return true;

        mem_w32(self + 0x288u, 0);
        page = mem_r32(top_node + 0x10u);

        cpu->r[0] = page;
        decomp_menu_page_start_enter_all(cpu);

        cpu->r[0] = page;
        decomp_menu_page_get_first_selectable(cpu);
        uint32_t first = cpu->r[0];
        mem_w32(self + 0x20u, first);
        if (first != 0) vcall1(cpu, first, 0x38u, 1u);

        vcall1(cpu, mem_r32(self + 0x1Cu), 0x0Cu, page);
    } else {
        uint32_t top_node = mem_r32(mem_r32(self + 0x10u) + 4u);
        if (top_node == 0) return true;
        page = mem_r32(top_node + 0x10u);
    }

    vcall0(cpu, page, 0x44u);
    vcall1(cpu, mem_r32(self + 0x1Cu), 0x14u, page);
    return true;
}

/* ========================================================================= */
/*  0x1004FFB8: CMenuSystem::FocusItemById(int id)                           */
/* ========================================================================= */
bool decomp_menu_sys_focus_item_by_id(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t id   = cpu->r[1];

    uint32_t top_node = mem_r32(mem_r32(self + 0x10u) + 4u);
    if (top_node == 0) return true;

    uint32_t page = mem_r32(top_node + 0x10u);
    uint32_t target = 0;
    if (page != 0) {
        cpu->r[0] = page; cpu->r[1] = id;
        decomp_menu_page_find_item(cpu);
        uint32_t item = cpu->r[0];
        if (item == 0) {
            cpu->r[0] = page;
            decomp_menu_page_get_first_selectable(cpu);
            target = cpu->r[0];
        } else {
            target = item_is_selectable(item) ? item : 0;
        }
    }

    cpu->r[0] = self; cpu->r[1] = target;
    decomp_menu_sys_set_focused_widget(cpu);
    return true;
}

/* ========================================================================= */
/*  0x10050058: CMenuSystem::Draw()                                          */
/* ========================================================================= */
bool decomp_menu_sys_draw(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t page = mem_r32(self + 0x14u);
    if (page == 0) {
        uint32_t top_node = mem_r32(mem_r32(self + 0x10u) + 4u);
        if (top_node != 0) page = mem_r32(top_node + 0x10u);
    }
    if (page == 0) return true;

    uint32_t rend = mem_r32(self + 0x18u);
    mem_w32(rend + 0x1F8u, 0);
    vcall1(cpu, page, 0x48u, rend);
    return true;
}

/* ========================================================================= */
/*  0x100500B8: CMenuSystem::PushPage(CMenuPage *page, bool animate)         */
/* ========================================================================= */
bool decomp_menu_sys_push_page(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t page = cpu->r[1];
    uint32_t anim = cpu->r[2];

    mem_w8(self + 0x290u, 0);
    uint32_t focused = mem_r32(self + 0x20u);
    if (focused != 0) vcall1(cpu, focused, 0x38u, 0);
    mem_w32(self + 0x20u, 0);

    if (page == 0) return true;

    mem_w32(self + 0x288u, 0);
    if (anim != 0) {
        if (mem_r32(self + 0x14u) == 0) {
            uint32_t top_node = mem_r32(mem_r32(self + 0x10u) + 4u);
            if (top_node != 0) {
                uint32_t old_page = mem_r32(top_node + 0x10u);
                mem_w32(self + 0x14u, old_page);
                vcall0(cpu, old_page, 0x58u);
                gcall2(cpu, FN_LIST_APPEND, mem_r32(self + 0x10u), page);
                return true;
            }
            gcall2(cpu, FN_LIST_APPEND, mem_r32(self + 0x10u), page);
            vcall1(cpu, mem_r32(self + 0x1Cu), 0x0Cu, page);
            cpu->r[0] = page;
            decomp_menu_page_start_enter_all(cpu);
        } else {
            gcall2(cpu, FN_LIST_APPEND, mem_r32(self + 0x10u), page);
            return true;
        }
    } else {
        mem_w32(self + 0x14u, 0);
        gcall2(cpu, FN_LIST_APPEND, mem_r32(self + 0x10u), page);
        vcall1(cpu, mem_r32(self + 0x1Cu), 0x0Cu, page);
        vcall0(cpu, page, 0x54u);
    }

    cpu->r[0] = page;
    decomp_menu_page_get_first_selectable(cpu);
    uint32_t first = cpu->r[0];
    mem_w32(self + 0x20u, first);
    if (first != 0) vcall1(cpu, first, 0x38u, 1u);
    return true;
}

/* ========================================================================= */
/*  0x100501E8: CMenuSystem::FindPage(int id)                                */
/* ========================================================================= */
bool decomp_menu_sys_find_page(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t id   = cpu->r[1];

    uint32_t node = mem_r32(mem_r32(self + 0x24u) + 8u);
    while (node != 0) {
        uint32_t pg = mem_r32(node + 0x10u);
        if (mem_r32(pg + 0x1Cu) == id) {
            cpu->r[0] = pg;
            return true;
        }
        node = mem_r32(node + 8u);
    }
    cpu->r[0] = 0;
    return true;
}

/* ========================================================================= */
/*  0x1005021C: CMenuSystem::PopPage(bool immediate)                         */
/* ========================================================================= */
bool decomp_menu_sys_pop_page(Cpu *cpu) {
    uint32_t self      = cpu->r[0];
    uint32_t immediate = cpu->r[1];

    mem_w8(self + 0x290u, 0);
    uint32_t focused = mem_r32(self + 0x20u);
    if (focused != 0) vcall1(cpu, focused, 0x38u, 0);
    mem_w32(self + 0x20u, 0);

    uint32_t node = mem_r32(mem_r32(self + 0x10u) + 4u);
    if (node == 0) return true;
    uint32_t page = mem_r32(node + 0x10u);
    if (page == 0) return true;

    if (immediate != 0) {
        vcall1(cpu, node, 8u, 3u);
        uint32_t top_node = mem_r32(mem_r32(self + 0x10u) + 4u);
        if (top_node == 0) return true;
        mem_w32(self + 0x288u, 0);
        uint32_t new_pg = mem_r32(top_node + 0x10u);
        if (new_pg == 0) return true;

        cpu->r[0] = new_pg;
        decomp_menu_page_get_first_selectable(cpu);
        uint32_t first = cpu->r[0];
        mem_w32(self + 0x20u, first);
        if (first != 0) vcall1(cpu, first, 0x38u, 1u);

        vcall1(cpu, mem_r32(self + 0x1Cu), 0x0Cu, new_pg);
        cpu->r[0] = new_pg;
        decomp_menu_page_start_enter_all(cpu);
    } else {
        vcall1(cpu, mem_r32(self + 0x1Cu), 0x10u, page);
        if (mem_r32(self + 0x14u) == 0) {
            cpu->r[0] = page;
            decomp_menu_page_reset_anim_all(cpu);
            vcall0(cpu, page, 0x58u);
            mem_w32(self + 0x14u, page);
        }
        uint32_t top_node = mem_r32(mem_r32(self + 0x10u) + 4u);
        if (top_node != 0) vcall1(cpu, top_node, 8u, 3u);
    }
    return true;
}

/* ========================================================================= */
/*  0x10050364: CMenuSystem::RefreshPage()                                   */
/* ========================================================================= */
bool decomp_menu_sys_refresh_page(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    decomp_menu_sys_get_top_page(cpu);
    uint32_t pg = cpu->r[0];
    if (pg != 0) vcall1(cpu, mem_r32(self + 0x1Cu), 0x18u, pg);
    return true;
}

/* ========================================================================= */
/*  0x10050390: CMenuSystem::IsActive()                                      */
/* ========================================================================= */
bool decomp_menu_sys_is_active(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    if (self == 0) { cpu->r[0] = 0; return true; }
    if (mem_r32(self + 0x14u) != 0) { cpu->r[0] = 1u; return true; }
    uint32_t top_node = mem_r32(mem_r32(self + 0x10u) + 4u);
    cpu->r[0] = (top_node != 0 && mem_r32(top_node + 0x10u) != 0) ? 1u : 0u;
    return true;
}

/* ========================================================================= */
/*  0x100503D0: CMenuSystem::ClearStack(bool immediate)                      */
/* ========================================================================= */
bool decomp_menu_sys_clear_stack(Cpu *cpu) {
    uint32_t self      = cpu->r[0];
    uint32_t immediate = cpu->r[1];

    mem_w8(self + 0x290u, 0);
    uint32_t focused = mem_r32(self + 0x20u);
    if (focused != 0) vcall1(cpu, focused, 0x38u, 0);
    mem_w32(self + 0x20u, 0);

    uint32_t top_node = mem_r32(mem_r32(self + 0x10u) + 4u);
    if (top_node == 0 || mem_r32(top_node + 0x10u) == 0) return true;

    uint32_t cur = mem_r32(top_node + 4u);
    mem_w8(self + 4u, 0);
    while (cur != 0) {
        uint32_t prev = mem_r32(cur + 4u);
        vcall1(cpu, mem_r32(self + 0x1Cu), 0x10u, mem_r32(cur + 0x10u));
        vcall1(cpu, cur, 8u, 3u);
        cur = prev;
    }

    cpu->r[0] = self; cpu->r[1] = immediate;
    decomp_menu_sys_pop_page(cpu);
    return true;
}

/* ========================================================================= */
/*  0x10050498: CMenuSystem::PopToPage(int target_id)                        */
/* ========================================================================= */
bool decomp_menu_sys_pop_to_page(Cpu *cpu) {
    uint32_t self      = cpu->r[0];
    uint32_t target_id = cpu->r[1];

    mem_w8(self + 0x290u, 0);
    uint32_t focused = mem_r32(self + 0x20u);
    if (focused != 0) vcall1(cpu, focused, 0x38u, 0);
    mem_w32(self + 0x20u, 0);

    uint32_t top_node = mem_r32(mem_r32(self + 0x10u) + 4u);
    if (top_node == 0 || mem_r32(top_node + 0x10u) == 0) return true;

    uint32_t cur = mem_r32(top_node + 4u);
    mem_w8(self + 4u, 0);
    while (cur != 0) {
        uint32_t prev = mem_r32(cur + 4u);
        uint32_t pg   = mem_r32(cur + 0x10u);
        vcall1(cpu, mem_r32(self + 0x1Cu), 0x10u, pg);
        cpu->r[0] = pg;
        decomp_menu_page_reset_anim_all(cpu);
        vcall1(cpu, cur, 8u, 3u);
        cur = prev;
        if (mem_r32(pg + 0x1Cu) == target_id) break;
    }

    cpu->r[0] = self; cpu->r[1] = 0;
    decomp_menu_sys_pop_page(cpu);
    return true;
}

/* ========================================================================= */
/*  0x1005057C: CMenuSystem::IsPageOnStack(int id)                           */
/* ========================================================================= */
bool decomp_menu_sys_is_page_on_stack(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t id   = cpu->r[1];

    uint32_t top = mem_r32(mem_r32(self + 0x10u) + 4u);
    if (top == 0 || mem_r32(top + 0x10u) == 0) {
        cpu->r[0] = 0;
        return true;
    }

    uint32_t node = top;
    while (node != 0) {
        uint32_t pg = mem_r32(node + 0x10u);
        if (pg != 0 && mem_r32(pg + 0x1Cu) == id) {
            cpu->r[0] = 1u;
            return true;
        }
        node = mem_r32(node + 4u);
    }
    cpu->r[0] = 0;
    return true;
}

/* ========================================================================= */
/*  0x100505EC: CMenuSystem::IsTopPageInRange(uint32_t lo, uint32_t hi)      */
/* ========================================================================= */
bool decomp_menu_sys_is_top_page_in_range(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t lo   = cpu->r[1];
    uint32_t hi   = cpu->r[2];

    if (lo <= hi) {
        uint32_t cur = lo;
        for (;;) {
            cpu->r[0] = self; cpu->r[1] = cur;
            decomp_menu_sys_is_top_page(cpu);
            if ((cpu->r[0] & 0xFFu) != 0) {
                cpu->r[0] = 1u;
                return true;
            }
            if (cur == hi) break;
            cur++;
        }
    }
    cpu->r[0] = 0;
    return true;
}

/* ========================================================================= */
/*  0x10050638: CMenuSystem::IsTopPage(int id)                               */
/* ========================================================================= */
bool decomp_menu_sys_is_top_page(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t id   = cpu->r[1];

    uint32_t top = mem_r32(mem_r32(self + 0x10u) + 4u);
    if (top == 0) { cpu->r[0] = 0; return true; }
    uint32_t pg = mem_r32(top + 0x10u);
    if (pg == 0) { cpu->r[0] = 0; return true; }
    cpu->r[0] = (mem_r32(pg + 0x1Cu) == id) ? 1u : 0u;
    return true;
}

/* ========================================================================= */
/*  0x10050674: CMenuSystem::UnwindToPage(int target_id)                     */
/* ========================================================================= */
bool decomp_menu_sys_unwind_to_page(Cpu *cpu) {
    uint32_t self      = cpu->r[0];
    uint32_t target_id = cpu->r[1];

    mem_w8(self + 0x290u, 0);
    uint32_t top_node = mem_r32(mem_r32(self + 0x10u) + 4u);
    if (top_node == 0 || mem_r32(top_node + 0x10u) == 0) return true;

    uint32_t cur = mem_r32(top_node + 4u);
    mem_w8(self + 4u, 0);
    while (cur != 0) {
        uint32_t prev = mem_r32(cur + 4u);
        uint32_t pg   = mem_r32(cur + 0x10u);
        if (mem_r32(pg + 0x1Cu) == target_id) break;
        vcall1(cpu, mem_r32(self + 0x1Cu), 0x10u, pg);
        cpu->r[0] = pg;
        decomp_menu_page_reset_anim_all(cpu);
        vcall1(cpu, cur, 8u, 3u);
        cur = prev;
    }

    cpu->r[0] = self; cpu->r[1] = 0;
    decomp_menu_sys_pop_page(cpu);
    return true;
}

/* ========================================================================= */
/*  0x10050734: CMenuSystem::SetFocusedWidget(CMenuItem *w)                  */
/* ========================================================================= */
bool decomp_menu_sys_set_focused_widget(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t w    = cpu->r[1];

    uint32_t old = mem_r32(self + 0x20u);
    if (old != 0) vcall1(cpu, old, 0x38u, 0);

    mem_w32(self + 0x20u, w);
    if (w != 0 && item_is_selectable(w)) {
        vcall1(cpu, mem_r32(self + 0x20u), 0x38u, 1u);
    }
    return true;
}

/* ========================================================================= */
/*  0x100507AC: CMenuSystem::SetRenderer(CRenderer *r)                       */
/* ========================================================================= */
bool decomp_menu_sys_set_renderer(Cpu *cpu) {
    mem_w32(cpu->r[0] + 0x18u, cpu->r[1]);
    return true;
}

/* ========================================================================= */
/*  0x100507B4: CMenuSystem::GetTopPage()                                    */
/* ========================================================================= */
bool decomp_menu_sys_get_top_page(Cpu *cpu) {
    uint32_t top = mem_r32(mem_r32(cpu->r[0] + 0x10u) + 4u);
    cpu->r[0] = (top != 0) ? mem_r32(top + 0x10u) : 0u;
    return true;
}

/* ========================================================================= */
/*  0x100507CC: CMenuSystem::IsTopPageAnimating()                            */
/* ========================================================================= */
bool decomp_menu_sys_is_top_page_animating(Cpu *cpu) {
    uint32_t top = mem_r32(mem_r32(cpu->r[0] + 0x10u) + 4u);
    if (top == 0) { cpu->r[0] = 0; return true; }
    uint32_t pg = mem_r32(top + 0x10u);
    cpu->r[0] = (pg != 0) ? mem_r8(pg + 0x120u) : 0u;
    return true;
}

/* ========================================================================= */
/*  0x10050800: CMenuSystem::HandleKey(int key, bool down, bool is_repeat)   */
/* ========================================================================= */
bool decomp_menu_sys_handle_key(Cpu *cpu) {
    uint32_t self      = cpu->r[0];
    int32_t  key       = (int32_t)cpu->r[1];
    uint32_t down      = cpu->r[2];
    uint32_t is_repeat = cpu->r[3];

    if (down == 0) {
        mem_w8(self + 0x290u, 0);
        mem_w32(self + 0x294u, 0xFFFFFFFFu);
        mem_w32(self + 0x298u, 0);
        cpu->r[0] = 1u;
        return true;
    }

    if ((int32_t)mem_r32(self + 0x294u) != key) {
        mem_w8(self + 0x290u, 1u);
        mem_w32(self + 0x294u, (uint32_t)key);
        mem_w32(self + 0x298u, gcall0(cpu, IMP_USER_TICK_COUNT));
    }

    uint32_t top = mem_r32(mem_r32(self + 0x10u) + 4u);
    if (top == 0) { cpu->r[0] = 1u; return true; }
    uint32_t page = mem_r32(top + 0x10u);
    if (page == 0) { cpu->r[0] = 1u; return true; }

    uint32_t focused = mem_r32(self + 0x20u);
    if (focused == 0) {
        if (mem_r8(page + 0x120u) != 0) { cpu->r[0] = 1u; return true; }
        if (key == 0x35 || key == 0xA4 || key == 0xA7) {
            mem_w8(self + 0x290u, 0);
            uint32_t obs = mem_r32(self + 0x1Cu);
            if (obs != 0) {
                cpu->r[0] = vcall2(cpu, obs, 8u, page, self + 0x2Cu) & 0xFFu;
                return true;
            }
        } else if (key == 0x37 || key == 0xA5) {
            mem_w8(self + 0x290u, 0);
            uint32_t obs = mem_r32(self + 0x1Cu);
            if (obs != 0) {
                cpu->r[0] = vcall2(cpu, obs, 8u, page, self + 0x158u) & 0xFFu;
                return true;
            }
        }
        cpu->r[0] = 1u;
        return true;
    }

    if (vcall2(cpu, focused, 0x34u, (uint32_t)key, is_repeat) != 0) {
        vcall2(cpu, mem_r32(self + 0x1Cu), 0x20u, 0x0Du, 1u);
        uint32_t obs = mem_r32(self + 0x1Cu);
        if (obs != 0) {
            cpu->r[0] = vcall2(cpu, obs, 8u, page, mem_r32(self + 0x20u)) & 0xFFu;
            return true;
        }
        cpu->r[0] = 1u;
        return true;
    }

    uint32_t next_focus = 0;
    if (key == 0x35 || key == 0xA4 || key == 0xA7) {
        mem_w8(self + 0x290u, 0);
        uint32_t w = mem_r32(self + 0x20u);
        if (item_is_selectable(w)) {
            vcall2(cpu, mem_r32(self + 0x1Cu), 0x20u, 0x0Au, 1u);
            w = mem_r32(self + 0x20u);
            if (mem_r8(w + 4u) != 0) {
                mem_w8(self + 4u, 1u);
            } else {
                uint32_t obs = mem_r32(self + 0x1Cu);
                if (obs != 0) {
                    cpu->r[0] = vcall2(cpu, obs, 8u, page, mem_r32(self + 0x20u)) & 0xFFu;
                    return true;
                }
            }
        }
    } else if (key == 0x37 || key == 0xA5) {
        mem_w8(self + 0x290u, 0);
        if (mem_r8(self + 4u) == 0) {
            uint32_t obs = mem_r32(self + 0x1Cu);
            if (obs != 0) {
                vcall2(cpu, obs, 0x20u, 0x0Au, 1u);
                obs = mem_r32(self + 0x1Cu);
                cpu->r[0] = vcall2(cpu, obs, 8u, page, self + 0x158u) & 0xFFu;
                return true;
            }
        }
    } else if (key == 0x0E || key == 0x0F || key == 0x10 || key == 0x11) {
        uint32_t dir = (key == 0x0E) ? 1u : (key == 0x10) ? 2u : (key == 0x0F) ? 3u : 4u;
        vcall2(cpu, mem_r32(self + 0x1Cu), 0x20u, 0x0Du, 1u);
        cpu->r[0] = page;
        cpu->r[1] = mem_r32(self + 0x20u);
        cpu->r[2] = dir;
        decomp_menu_page_navigate(cpu);
        next_focus = cpu->r[0];
    }

    if (next_focus != 0) {
        vcall1(cpu, mem_r32(self + 0x20u), 0x38u, 0);
        mem_w32(self + 0x20u, next_focus);
        vcall1(cpu, next_focus, 0x38u, 1u);
    }

    cpu->r[0] = 1u;
    return true;
}

/* ========================================================================= */
/*  0x10050BB8: CMenuItem::CMenuItem(id, x, y, w, h, selectable)             */
/* ========================================================================= */
bool decomp_menu_item_ctor(Cpu *cpu) {
    uint32_t self       = cpu->r[0];
    uint32_t id         = cpu->r[1];
    int32_t  x          = (int32_t)cpu->r[2];
    int32_t  y          = (int32_t)cpu->r[3];
    int32_t  w          = (int32_t)mem_r32(cpu->r[13] + 0u);
    int32_t  h          = (int32_t)mem_r32(cpu->r[13] + 4u);
    uint8_t  selectable = mem_r8(cpu->r[13] + 8u);

    gcall1(cpu, IMP_CBASE_CTOR, self);
    mem_w32(self, VTBL_MENU_ITEM);

    for (uint32_t i = 0; i < 12u; i++) {
        write_vert4(self + 0x24u + i * 0x10u, 0, 0, 0, 0x1000);
    }

    mem_w32(self + 0xF8u, 0);
    mem_w32(self + 0x104u, 0);
    mem_w32(self + 0x108u, 0);
    mem_w32(self + 0x10Cu, 0);
    mem_w32(self + 0x110u, 0);
    mem_w32(self + 0x114u, 0);
    mem_w32(self + 0x118u, 0);
    mem_w32(self + 0x11Cu, 0);

    mem_w8(self + 0x04u, 0);
    mem_w32(self + 0x08u, (uint32_t)y);
    mem_w32(self + 0x0Cu, (uint32_t)x);
    mem_w32(self + 0x10u, (uint32_t)w);
    mem_w32(self + 0x14u, (uint32_t)h);
    mem_w8(self + 0x18u, selectable);
    mem_w8(self + 0x19u, 1u);
    mem_w32(self + 0x1Cu, id);
    mem_w8(self + 0xE4u, 0);

    mem_w32(self + 0xE8u, (uint32_t)y);
    mem_w32(self + 0xECu, (uint32_t)x);
    mem_w32(self + 0xF0u, (uint32_t)w);
    mem_w32(self + 0xF4u, (uint32_t)h);

    mem_w32(self + 0xF8u, 0x1000u);
    mem_w32(self + 0xFCu, 0);
    mem_w32(self + 0x100u, 0);
    mem_w8(self + 0x120u, 0);
    mem_w8(self + 0x128u, 0);

    menu_item_build_all_verts(self);
    cpu->r[0] = self;
    return true;
}

/* ========================================================================= */
/*  0x10050F08: CMenuItem::CMenuItem()                                       */
/* ========================================================================= */
bool decomp_menu_item_default_ctor(Cpu *cpu) {
    uint32_t self = cpu->r[0];

    gcall1(cpu, IMP_CBASE_CTOR, self);
    mem_w32(self, VTBL_MENU_ITEM);

    for (uint32_t i = 0; i < 12u; i++) {
        write_vert4(self + 0x24u + i * 0x10u, 0, 0, 0, 0x1000);
    }

    mem_w32(self + 0xF8u, 0);
    mem_w32(self + 0x104u, 0);
    mem_w32(self + 0x108u, 0);
    mem_w32(self + 0x10Cu, 0);
    mem_w32(self + 0x110u, 0);
    mem_w32(self + 0x114u, 0);
    mem_w32(self + 0x118u, 0);
    mem_w32(self + 0x11Cu, 0);
    mem_w32(self + 0x08u, 0);
    mem_w32(self + 0x0Cu, 0);
    mem_w32(self + 0x10u, 0);
    mem_w32(self + 0x14u, 0);
    mem_w8(self + 0x18u, 0);

    cpu->r[0] = self;
    return true;
}

/* ========================================================================= */
/*  0x10050F98: CMenuItem::~CMenuItem(int flags)                             */
/* ========================================================================= */
bool decomp_menu_item_dtor(Cpu *cpu) {
    uint32_t self  = cpu->r[0];
    uint32_t flags = cpu->r[1];
    mem_w32(self, VTBL_MENU_ITEM);
    gcall2(cpu, IMP_CBASE_DTOR, self, flags);
    return true;
}

/* ========================================================================= */
/*  0x10050FC8: CMenuItem::Update()                                          */
/* ========================================================================= */
bool decomp_menu_item_update(Cpu *cpu) {
    uint32_t self = cpu->r[0];

    if (mem_r8(self + 0x120u) != 0) {
        uint32_t rem = mem_r32(self + 0x124u);
        if (rem == 0) {
            mem_w8(self + 0x120u, 0);
        } else {
            int32_t scale = (int32_t)mem_r32(self + 0xF8u) + (int32_t)mem_r32(self + 0x114u);
            mem_w32(self + 0xF8u, (uint32_t)scale);
            int32_t y_fp = (int32_t)mem_r32(self + 0x104u) + (int32_t)mem_r32(self + 0x110u);
            mem_w32(self + 0x104u, (uint32_t)y_fp);
            mem_w32(self + 0x08u, (uint32_t)fp12_to_int(y_fp));
            mem_w32(self + 0x124u, rem - 1u);
        }
        int32_t h_fp = (int32_t)mem_r32(self + 0xF8u) * (int32_t)mem_r32(self + 0xF4u);
        int32_t h = fp12_to_int(h_fp);
        if (h <= 3) h = 4;
        mem_w32(self + 0x14u, (uint32_t)h);
    } else if (mem_r8(self + 0x128u) != 0) {
        if (mem_r32(self + 0x124u) == 0) {
            int32_t fade = (int32_t)mem_r32(self + 0x118u);
            if ((float)fade > 0.0f) {
                mem_w32(self + 0x118u, (uint32_t)(fade - 0x200));
            } else {
                mem_w32(self + 0x118u, 0);
                mem_w32(self + 0x124u, 1u);
            }
        } else {
            int32_t fade = (int32_t)mem_r32(self + 0x118u);
            if ((float)fade < 4096.0f) {
                mem_w32(self + 0x118u, (uint32_t)(fade + 0x200));
            } else {
                mem_w32(self + 0x118u, 0x1000u);
                mem_w32(self + 0x124u, 0);
            }
        }
    } else {
        if (mem_r32(self + 0x124u) == 0) {
            int32_t pulse = (int32_t)mem_r32(self + 0x11Cu);
            if ((float)pulse > 2048.0f) {
                mem_w32(self + 0x11Cu, (uint32_t)(pulse - 0x100));
            } else {
                mem_w32(self + 0x11Cu, 0x800u);
                mem_w32(self + 0x124u, 1u);
            }
        } else {
            int32_t pulse = (int32_t)mem_r32(self + 0x11Cu);
            if ((float)pulse < 4096.0f) {
                mem_w32(self + 0x11Cu, (uint32_t)(pulse + 0x100));
            } else {
                mem_w32(self + 0x11Cu, 0x1000u);
                mem_w32(self + 0x124u, 0);
            }
        }
    }

    if (mem_r8(self + 0x128u) == 0) {
        int32_t fade = (int32_t)mem_r32(self + 0x118u);
        if ((float)fade > 0.0f) {
            mem_w32(self + 0x118u, (uint32_t)(fade - 0x200));
        }
    }

    mem_w32(self + 0x0Cu, mem_r32(self + 0xECu));
    mem_w32(self + 0x10u, mem_r32(self + 0xF0u));
    menu_item_build_all_verts(self);
    return true;
}

/* ========================================================================= */
/*  0x100515A4: CMenuItem::Draw(CRenderer *rend)                             */
/* ========================================================================= */
bool decomp_menu_item_draw(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t rend = cpu->r[1];

    mem_w8(rend + 0x288u, 0);

    /* Set identity 4x4 fixed-point matrix at rend+4 */
    for (uint32_t i = 0; i < 16u; i++) {
        mem_w32(rend + 4u + i * 4u, (i % 5u == 0) ? 0x1000u : 0u);
    }

    int32_t fade = (int32_t)mem_r32(self + 0x118u);
    uint32_t bg_col = lerp_rgb444_white(mem_r32(rend + 0x2BCu), fade);

    uint32_t verts_va = self + 0x24u;
    uint32_t saved_sp = cpu->r[13];
    if (gl_widescreen_active()) {
        float pl, pr;
        gl_renderer_get_proj_x(&pl, &pr);
        int32_t left_fp  = (int32_t)floorf(pl - 2.0f) << 12;
        int32_t right_fp = (int32_t)ceilf(pr + 2.0f) << 12;

        uint32_t tmp_va = saved_sp - 192u;
        cpu->r[13] = tmp_va;
        memcpy(mem_ptr(tmp_va), mem_ptr(self + 0x24u), 192u);
        if ((int32_t)mem_r32(tmp_va + 0x40u) == 0 && (int32_t)mem_r32(tmp_va + 0x50u) == 0) {
            mem_w32(tmp_va + 0x40u, (uint32_t)left_fp);
            mem_w32(tmp_va + 0x50u, (uint32_t)left_fp);
        }
        if ((int32_t)mem_r32(tmp_va + 0xA0u) == 0xAF000 && (int32_t)mem_r32(tmp_va + 0xB0u) == 0xAF000) {
            mem_w32(tmp_va + 0xA0u, (uint32_t)right_fp);
            mem_w32(tmp_va + 0xB0u, (uint32_t)right_fp);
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
    call_rend_draw_prims(cpu, rend, 0x31u, 0, 12u, RO_MENU_ITEM_BG_IDX, 0x1Eu, 0);

    if (mem_r8(self + 0xE4u) != 0 && mem_r8(self + 0x18u) != 0) {
        int32_t sum = (int32_t)mem_r32(self + 0x118u) + (int32_t)mem_r32(self + 0x11Cu);
        if (sum > 0x1000) sum = 0x1000;
        int32_t alpha = fp12_to_int(fp12_mul(sum, 0xF000));
        uint32_t lut = mem_r32(rend + 0x268u);
        uint32_t base_col = mem_r32(rend + 0x2B0u);
        uint32_t idx = (base_col | ((uint32_t)alpha << 12)) << 1;
        uint32_t col16 = (uint32_t)mem_r8(lut + idx) | ((uint32_t)mem_r8(lut + idx + 1u) << 8);
        mem_w32(rend + 0x1D8u, col16);
        mem_w32(rend + 0x1E0u, 1u);
        gcall2(cpu, FN_REND_SET_BLEND_MASK, rend, 0xFFFFFFF0u);
        call_rend_draw_prims(cpu, rend, 0x122u, 0, 12u, RO_MENU_ITEM_WING1_IDX, 6u, 0);
        call_rend_draw_prims(cpu, rend, 0x122u, 0, 12u, RO_MENU_ITEM_WING2_IDX, 6u, 0);

        uint32_t txt_col = lerp_rgb444_white(mem_r32(rend + 0x2B0u), (int32_t)mem_r32(self + 0x118u));
        mem_w32(rend + 0x1D8u, txt_col);
        mem_w32(rend + 0x1E0u, 1u);
    } else {
        uint32_t txt_col = lerp_rgb444_white(mem_r32(rend + 0x2B4u), (int32_t)mem_r32(self + 0x118u));
        mem_w32(rend + 0x1D8u, txt_col);
        mem_w32(rend + 0x1E0u, 1u);
    }

    gcall1(cpu, FN_REND_FLUSH_STATE, rend);
    mem_w8(rend + 0x288u, 1u);
    gcall2(cpu, FN_REND_SET_BLEND_MASK, rend, 0xFFFFFFFFu);

    if (mem_r8(self + 0x18u) == 0) {
        mem_w32(rend + 0x1D8u, mem_r32(rend + 0x2B8u));
        mem_w32(rend + 0x1E0u, 1u);
    }
    return true;
}

/* ========================================================================= */
/*  0x10051D78: CMenuItem::Translate(int dx, int dy)                         */
/* ========================================================================= */
bool decomp_menu_item_translate(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    int32_t  dx   = (int32_t)cpu->r[1];
    int32_t  dy   = (int32_t)cpu->r[2];

    mem_w32(self + 0x08u, (uint32_t)((int32_t)mem_r32(self + 0x08u) + dy));
    mem_w32(self + 0x0Cu, (uint32_t)((int32_t)mem_r32(self + 0x0Cu) + dx));

    int32_t dx_fp = dx << 12;
    int32_t dy_fp = dy << 12;
    for (uint32_t i = 0; i < 4u; i++) {
        uint32_t va = self + 0x24u + i * 0x10u;
        mem_w32(va + 0u, (uint32_t)((int32_t)mem_r32(va + 0u) + dx_fp));
        mem_w32(va + 4u, (uint32_t)((int32_t)mem_r32(va + 4u) + dy_fp));
    }
    return true;
}

/* ========================================================================= */
/*  0x10051DD8: CMenuItem::Resize(int w, int h)                              */
/* ========================================================================= */
bool decomp_menu_item_resize(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    int32_t  w    = (int32_t)cpu->r[1];
    int32_t  h    = (int32_t)cpu->r[2];

    mem_w32(self + 0x10u, (uint32_t)w);
    mem_w32(self + 0x14u, (uint32_t)h);

    int32_t x0 = (int32_t)mem_r32(self + 0x24u);
    int32_t y0 = (int32_t)mem_r32(self + 0x28u);
    mem_w32(self + 0x34u, (uint32_t)(x0 + (w << 12)));
    mem_w32(self + 0x48u, (uint32_t)(y0 + (h << 12)));
    mem_w32(self + 0x54u, (uint32_t)(x0 + (w << 12)));
    mem_w32(self + 0x58u, (uint32_t)(y0 + (h << 12)));
    return true;
}

/* ========================================================================= */
/*  0x10051E40: CMenuItem::StartEnterAnim()                                  */
/* ========================================================================= */
bool decomp_menu_item_start_enter_anim(Cpu *cpu) {
    uint32_t self = cpu->r[0];

    mem_w8(self + 0x120u, 1u);
    mem_w32(self + 0xF8u, 0);
    mem_w32(self + 0x104u, 0x68000u);
    mem_w32(self + 0x124u, 4u);
    mem_w32(self + 0x118u, 0x1000u);

    int32_t dscale = fp12_div_by_frames(0x1000, 4);
    mem_w32(self + 0x114u, (uint32_t)dscale);

    int32_t target_y = (int32_t)mem_r32(self + 0xE8u);
    int32_t dy_total = (target_y << 12) - (int32_t)mem_r32(self + 0x104u);
    int32_t dy_step  = fp12_div_by_frames(dy_total, 4);
    mem_w32(self + 0x110u, (uint32_t)dy_step);

    mem_w32(self + 0x08u, (uint32_t)fp12_to_int((int32_t)mem_r32(self + 0x104u)));
    mem_w32(self + 0x0Cu, (uint32_t)fp12_to_int((int32_t)mem_r32(self + 0x108u)));
    menu_item_build_box_verts(self);
    return true;
}

/* ========================================================================= */
/*  0x10052030: CMenuItem::SnapToRest()                                      */
/* ========================================================================= */
bool decomp_menu_item_snap_to_rest(Cpu *cpu) {
    uint32_t self = cpu->r[0];

    mem_w8(self + 0x120u, 0);
    mem_w32(self + 0xF8u, 0x1000u);
    mem_w32(self + 0x124u, 0);
    mem_w32(self + 0x118u, 0);

    int32_t orig_y = (int32_t)mem_r32(self + 0xE8u);
    int32_t orig_x = (int32_t)mem_r32(self + 0xECu);
    mem_w32(self + 0x08u, (uint32_t)orig_y);
    mem_w32(self + 0x104u, (uint32_t)(orig_y << 12));
    mem_w32(self + 0x0Cu, (uint32_t)orig_x);
    mem_w32(self + 0x108u, (uint32_t)(orig_x << 12));
    mem_w32(self + 0x10u, mem_r32(self + 0xF0u));
    mem_w32(self + 0x14u, mem_r32(self + 0xF4u));

    menu_item_build_box_verts(self);
    return true;
}

/* ========================================================================= */
/*  0x10052164: CMenuItem::StartExitAnim()                                   */
/* ========================================================================= */
bool decomp_menu_item_start_exit_anim(Cpu *cpu) {
    uint32_t self = cpu->r[0];

    mem_w8(self + 0x120u, 1u);
    mem_w32(self + 0xF8u, 0x1000u);
    mem_w32(self + 0x124u, 4u);

    mem_w32(self + 0x114u, (uint32_t)fp12_div_by_frames(-0x1000, 4));
    int32_t dy = (0x68 - (int32_t)mem_r32(self + 0xE8u)) << 12;
    mem_w32(self + 0x110u, (uint32_t)fp12_div_by_frames(dy, 4));
    return true;
}

/* ========================================================================= */
/*  0x10052218: CMenuItem::SetPos(int x, int y)                              */
/* ========================================================================= */
bool decomp_menu_item_set_pos(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    int32_t  x    = (int32_t)cpu->r[1];
    int32_t  y    = (int32_t)cpu->r[2];

    int32_t old_x = (int32_t)mem_r32(self + 0xECu);
    int32_t old_y = (int32_t)mem_r32(self + 0xE8u);
    mem_w32(self + 0xECu, (uint32_t)x);
    mem_w32(self + 0xE8u, (uint32_t)y);
    vcall2(cpu, self, 0x1Cu, (uint32_t)(x - old_x), (uint32_t)(y - old_y));
    return true;
}

/* ========================================================================= */
/*  0x1005224C / 0x10052250: CMenuItem no-op virtuals                        */
/* ========================================================================= */
bool decomp_menu_item_noop1(Cpu *cpu) { (void)cpu; return true; }
bool decomp_menu_item_noop2(Cpu *cpu) { (void)cpu; return true; }

/* ========================================================================= */
/*  0x10052260 / 0x100522A4 / 0x100522E8: CMenuDummyItem                     */
/* ========================================================================= */
bool decomp_menu_dummy_ctor1(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    int32_t  w    = (int32_t)mem_r32(cpu->r[13] + 0u);
    int32_t  h    = (int32_t)mem_r32(cpu->r[13] + 4u);
    uint8_t  sel  = mem_r8(cpu->r[13] + 8u);
    call_menu_item_ctor(cpu, self, cpu->r[1], (int32_t)cpu->r[2], (int32_t)cpu->r[3], w, h, sel);
    mem_w32(self, VTBL_MENU_DUMMY);
    cpu->r[0] = self;
    return true;
}

bool decomp_menu_dummy_ctor2(Cpu *cpu) {
    return decomp_menu_dummy_ctor1(cpu);
}

bool decomp_menu_dummy_dtor(Cpu *cpu) {
    mem_w32(cpu->r[0], VTBL_MENU_DUMMY);
    return decomp_menu_item_dtor(cpu);
}

/* ========================================================================= */
/*  0x10052F3C / 0x10052F64: CMenuSpacer                                     */
/* ========================================================================= */
bool decomp_menu_spacer_ctor(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    gcall1(cpu, IMP_CBASE_CTOR, self);
    mem_w32(self, VTBL_MENU_SPACER);
    cpu->r[0] = self;
    return true;
}

bool decomp_menu_spacer_dtor(Cpu *cpu) {
    uint32_t self  = cpu->r[0];
    uint32_t flags = cpu->r[1];
    mem_w32(self, VTBL_MENU_SPACER);
    gcall2(cpu, IMP_CBASE_DTOR, self, flags);
    return true;
}

/* ========================================================================= */
/*  0x100522F8: CMenuPage::CMenuPage(id, x, y, w, h, items, flag, layout)    */
/* ========================================================================= */
bool decomp_menu_page_ctor(Cpu *cpu) {
    uint32_t self   = cpu->r[0];
    uint32_t id     = cpu->r[1];
    int32_t  x      = (int32_t)cpu->r[2];
    int32_t  y      = (int32_t)cpu->r[3];
    int32_t  w      = (int32_t)mem_r32(cpu->r[13] + 0x00u);
    int32_t  h      = (int32_t)mem_r32(cpu->r[13] + 0x04u);
    uint32_t items  = mem_r32(cpu->r[13] + 0x08u);
    uint8_t  flag   = mem_r8(cpu->r[13] + 0x0Cu);
    uint32_t layout = mem_r32(cpu->r[13] + 0x10u);

    call_menu_item_ctor(cpu, self, id, x, y, w, h, 1u);
    mem_w32(self, VTBL_MENU_PAGE);
    mem_w32(self + 0x130u, items);
    mem_w32(self + 0x0Cu, (uint32_t)x);
    mem_w32(self + 0x08u, (uint32_t)y);
    mem_w32(self + 0x10u, (uint32_t)w);
    mem_w32(self + 0x14u, (uint32_t)h);
    mem_w8(self + 0x12Cu, flag);
    mem_w32(self + 0x134u, 0);

    if (layout == 1u) {
        if (items != 0) {
            uint32_t idx = 0;
            while (mem_r32(items + idx * 4u) != 0) {
                uint32_t it = mem_r32(items + idx * 4u);
                mem_w32(it + 0x20u, self);
                idx++;
            }
            mem_w32(self + 0x134u, idx - 1u);
        }
    } else if (layout == 2u) {
        uint32_t cnt = 0;
        while (mem_r32(items + cnt * 4u) != 0) cnt++;
        int32_t span = (int32_t)(cnt - 1u) * 0x18;
        int32_t cur_y = (0xBC - span) >> 1;
        uint32_t idx = 0;
        while (mem_r32(items + idx * 4u) != 0) {
            uint32_t it = mem_r32(items + idx * 4u);
            mem_w32(it + 0x20u, self);
            vcall2(cpu, it, 0x24u, mem_r32(it + 0xECu), (uint32_t)cur_y);
            cur_y += 0x18;
            idx++;
        }
        mem_w32(self + 0x134u, idx - 1u);
    }

    mem_w32(self + 0xFCu, 0);
    mem_w32(self + 0x100u, 0);
    mem_w32(self + 0x104u, 0);
    mem_w32(self + 0x108u, 0);
    mem_w32(self + 0x10Cu, 0);
    mem_w32(self + 0x110u, 0);
    mem_w8(self + 0x120u, 0);

    cpu->r[0] = self;
    return true;
}

/* ========================================================================= */
/*  0x10052490: CMenuPage::~CMenuPage(int flags)                             */
/* ========================================================================= */
bool decomp_menu_page_dtor(Cpu *cpu) {
    uint32_t self  = cpu->r[0];
    uint32_t flags = cpu->r[1];

    mem_w32(self, VTBL_MENU_PAGE);
    uint32_t idx = 0;
    while (mem_r32(mem_r32(self + 0x130u) + idx * 4u) != 0) {
        uint32_t it = mem_r32(mem_r32(self + 0x130u) + idx * 4u);
        if (it != 0) vcall1(cpu, it, 8u, 3u);
        mem_w32(mem_r32(self + 0x130u) + idx * 4u, 0);
        idx++;
    }
    uint32_t arr = mem_r32(self + 0x130u);
    if (arr != 0) gcall1(cpu, IMP_BUILTIN_VEC_DELETE, arr);
    mem_w32(self + 0x130u, 0);

    cpu->r[0] = self; cpu->r[1] = flags;
    return decomp_menu_item_dtor(cpu);
}

/* ========================================================================= */
/*  0x10052528: CMenuPage::StartExitAnim()                                   */
/* ========================================================================= */
bool decomp_menu_page_start_exit_anim(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t idx = 0;
    while (mem_r32(mem_r32(self + 0x130u) + idx * 4u) != 0) {
        uint32_t it = mem_r32(mem_r32(self + 0x130u) + idx * 4u);
        vcall0(cpu, it, 0x58u);
        idx++;
    }
    mem_w8(self + 0x120u, 1u);
    return true;
}

/* ========================================================================= */
/*  0x10052584: CMenuPage::Update()                                          */
/* ========================================================================= */
bool decomp_menu_page_update(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    mem_w8(self + 0x120u, 0);
    uint32_t idx = 0;
    while (mem_r32(mem_r32(self + 0x130u) + idx * 4u) != 0) {
        uint32_t it = mem_r32(mem_r32(self + 0x130u) + idx * 4u);
        vcall0(cpu, it, 0x44u);
        it = mem_r32(mem_r32(self + 0x130u) + idx * 4u);
        uint8_t any = (mem_r8(self + 0x120u) != 0 || mem_r8(it + 0x120u) != 0) ? 1u : 0u;
        mem_w8(self + 0x120u, any);
        idx++;
    }
    return true;
}

/* ========================================================================= */
/*  0x10052604: CMenuPage::Translate(int dx, int dy)                         */
/* ========================================================================= */
bool decomp_menu_page_translate(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t dx   = cpu->r[1];
    uint32_t dy   = cpu->r[2];

    decomp_menu_item_translate(cpu);

    uint32_t idx = 0;
    while (mem_r32(mem_r32(self + 0x130u) + idx * 4u) != 0) {
        uint32_t it = mem_r32(mem_r32(self + 0x130u) + idx * 4u);
        vcall2(cpu, it, 0x1Cu, dx, dy);
        idx++;
    }
    return true;
}

/* ========================================================================= */
/*  0x10052668: CMenuPage::Draw(CRenderer *rend)                             */
/* ========================================================================= */
bool decomp_menu_page_draw(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t rend = cpu->r[1];
    if (mem_r8(self + 0x19u) == 0) return true;

    uint32_t idx = 0;
    while (mem_r32(mem_r32(self + 0x130u) + idx * 4u) != 0) {
        uint32_t it = mem_r32(mem_r32(self + 0x130u) + idx * 4u);
        if (mem_r8(it + 0x19u) != 0) {
            vcall1(cpu, it, 0x48u, rend);
        }
        idx++;
    }
    return true;
}

/* ========================================================================= */
/*  0x100526D4: CMenuPage::SetPos(int x, int y)                              */
/* ========================================================================= */
bool decomp_menu_page_set_pos(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    int32_t  x    = (int32_t)cpu->r[1];
    int32_t  y    = (int32_t)cpu->r[2];

    int32_t cur_x = (int32_t)mem_r32(self + 0x0Cu);
    int32_t cur_y = (int32_t)mem_r32(self + 0x08u);
    vcall2(cpu, self, 0x1Cu, (uint32_t)(x - cur_x), (uint32_t)(y - cur_y));
    return true;
}

/* ========================================================================= */
/*  0x10052700: CMenuPage::StartSlideTo(int tx, int ty)                      */
/* ========================================================================= */
bool decomp_menu_page_start_slide_to(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    int32_t  tx   = (int32_t)cpu->r[1];
    int32_t  ty   = (int32_t)cpu->r[2];

    mem_w32(self + 0x100u, (uint32_t)tx);
    mem_w32(self + 0xFCu,  (uint32_t)ty);
    int32_t x_fp = (int32_t)mem_r32(self + 0x0Cu) << 12;
    int32_t y_fp = (int32_t)mem_r32(self + 0x08u) << 12;
    mem_w32(self + 0x108u, (uint32_t)x_fp);
    mem_w32(self + 0x104u, (uint32_t)y_fp);
    mem_w32(self + 0x10Cu, (uint32_t)(((tx << 12) - x_fp) / 15));
    mem_w32(self + 0x110u, (uint32_t)(((ty << 12) - y_fp) / 15));
    mem_w8(self + 0x120u, 1u);
    return true;
}

/* ========================================================================= */
/*  0x10052788 / 0x100527D8 / 0x10052828: CMenuPage item anim broadcast      */
/* ========================================================================= */
bool decomp_menu_page_start_enter_all(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t idx = 0;
    while (mem_r32(mem_r32(self + 0x130u) + idx * 4u) != 0) {
        vcall0(cpu, mem_r32(mem_r32(self + 0x130u) + idx * 4u), 0x4Cu);
        idx++;
    }
    return true;
}

bool decomp_menu_page_snap_all(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t idx = 0;
    while (mem_r32(mem_r32(self + 0x130u) + idx * 4u) != 0) {
        vcall0(cpu, mem_r32(mem_r32(self + 0x130u) + idx * 4u), 0x54u);
        idx++;
    }
    return true;
}

bool decomp_menu_page_reset_anim_all(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t idx = 0;
    while (mem_r32(mem_r32(self + 0x130u) + idx * 4u) != 0) {
        vcall0(cpu, mem_r32(mem_r32(self + 0x130u) + idx * 4u), 0x50u);
        idx++;
    }
    return true;
}

/* ========================================================================= */
/*  0x10052878: CMenuPage::FindItem(int id)                                  */
/* ========================================================================= */
bool decomp_menu_page_find_item(Cpu *cpu) {
    uint32_t arr = mem_r32(cpu->r[0] + 0x130u);
    uint32_t id  = cpu->r[1];
    uint32_t idx = 0;
    for (;;) {
        uint32_t it = mem_r32(arr + idx * 4u);
        if (it == 0) { cpu->r[0] = 0; return true; }
        if (mem_r32(it + 0x1Cu) == id) { cpu->r[0] = it; return true; }
        idx++;
    }
}

/* ========================================================================= */
/*  0x100528B8: CMenuPage::GetFirstSelectable()                              */
/* ========================================================================= */
bool decomp_menu_page_get_first_selectable(Cpu *cpu) {
    uint32_t arr = mem_r32(cpu->r[0] + 0x130u);
    uint32_t idx = 0;
    for (;;) {
        uint32_t it = mem_r32(arr + idx * 4u);
        if (it == 0) { cpu->r[0] = 0; return true; }
        if (item_is_selectable(it)) { cpu->r[0] = it; return true; }
        idx++;
    }
}

/* ========================================================================= */
/*  0x10052928: CMenuPage::Navigate(CMenuItem *cur, int dir)                 */
/* ========================================================================= */
bool decomp_menu_page_navigate(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t cur  = cpu->r[1];
    uint32_t dir  = cpu->r[2];

    if (cur == 0) { cpu->r[0] = 0; return true; }

    uint32_t arr = mem_r32(self + 0x130u);
    int32_t count = 0;
    int32_t first_sel = -1;
    int32_t last_sel  = -1;

    while (mem_r32(arr + (uint32_t)count * 4u) != 0) {
        uint32_t it = mem_r32(arr + (uint32_t)count * 4u);
        if (item_is_selectable(it)) {
            if (first_sel == -1) first_sel = count;
            last_sel = count;
        }
        count++;
    }

    int32_t next_idx = first_sel;
    int32_t prev_idx = last_sel;
    bool found_cur = false;

    for (int32_t i = 0; mem_r32(arr + (uint32_t)i * 4u) != 0; i++) {
        uint32_t it = mem_r32(arr + (uint32_t)i * 4u);
        if (it == cur) {
            found_cur = true;
            continue;
        }
        if (found_cur) {
            if (item_is_selectable(it)) {
                next_idx = i;
                break;
            }
        } else {
            if (item_is_selectable(it)) {
                prev_idx = i;
            }
        }
    }

    uint32_t prev_item = (prev_idx >= 0) ? mem_r32(arr + (uint32_t)prev_idx * 4u) : 0u;
    uint32_t next_item = (next_idx >= 0) ? mem_r32(arr + (uint32_t)next_idx * 4u) : 0u;
    uint32_t best_up   = 0;
    uint32_t best_dn   = 0;

    if (dir == 2u) {
        int32_t best_dy = 1000;
        int32_t best_dx = 1000;
        if (prev_idx != -1) {
            bool started = false;
            int32_t idx = prev_idx;
            for (;;) {
                int32_t k = (idx + count) % count;
                if (started && idx == prev_idx) break;
                started = true;
                if (k < 0) break;
                uint32_t cand = mem_r32(arr + (uint32_t)k * 4u);
                if (cand == cur) break;
                if (item_is_selectable(cand)) {
                    int32_t dy = (int32_t)mem_r32(cur + 0xE8u) - (int32_t)mem_r32(cand + 0xE8u);
                    if (dy > 0 && dy <= best_dy) {
                        int32_t dx = (int32_t)mem_r32(cand + 0xECu) - (int32_t)mem_r32(cur + 0xECu);
                        if (dx < 0) dx = -dx;
                        if (dx <= best_dx) {
                            best_dx = dx;
                            best_dy = dy;
                            best_up = cand;
                        }
                    }
                }
                idx--;
            }
        }
    } else if (dir == 4u) {
        int32_t best_dy = 1000;
        int32_t best_dx = 1000;
        if (next_idx != -1) {
            bool started = false;
            int32_t k = next_idx;
            for (;;) {
                if (mem_r32(arr + (uint32_t)k * 4u) == 0) k = 0;
                if (started && k == next_idx) break;
                started = true;
                uint32_t cand = mem_r32(arr + (uint32_t)k * 4u);
                if (cand == cur) break;
                if (item_is_selectable(cand)) {
                    int32_t dy = (int32_t)mem_r32(cand + 0xE8u) - (int32_t)mem_r32(cur + 0xE8u);
                    if (dy > 0 && dy <= best_dy) {
                        int32_t dx = (int32_t)mem_r32(cand + 0xECu) - (int32_t)mem_r32(cur + 0xECu);
                        if (dx < 0) dx = -dx;
                        if (dx <= best_dx) {
                            best_dx = dx;
                            best_dy = dy;
                            best_dn = cand;
                        }
                    }
                }
                k++;
            }
        }
    }

    uint32_t res = cur;
    switch (dir) {
    case 1u: {
        int32_t half_h = (int32_t)mem_r32(cur + 0xF4u) >> 1;
        int32_t dy = (int32_t)mem_r32(cur + 8u) - (int32_t)mem_r32(prev_item + 8u);
        if (dy < 0) dy = -dy;
        if (dy < half_h) res = prev_item;
        break;
    }
    case 2u:
        if (best_up != 0) {
            res = best_up;
        } else if (last_sel != -1) {
            uint32_t it = mem_r32(arr + (uint32_t)last_sel * 4u);
            if (it != cur) res = it;
            else if (prev_idx != -1) res = mem_r32(arr + (uint32_t)prev_idx * 4u);
        }
        break;
    case 3u: {
        int32_t half_h = (int32_t)mem_r32(cur + 0xF4u) >> 1;
        int32_t dy = (int32_t)mem_r32(next_item + 8u) - (int32_t)mem_r32(cur + 8u);
        if (dy < 0) dy = -dy;
        if (dy < half_h) res = next_item;
        break;
    }
    case 4u:
        if (best_dn != 0) {
            res = best_dn;
        } else if (first_sel != -1) {
            uint32_t it = mem_r32(arr + (uint32_t)first_sel * 4u);
            if (it != cur) res = it;
            else if (next_idx != -1) res = mem_r32(arr + (uint32_t)next_idx * 4u);
        }
        break;
    default:
        break;
    }

    cpu->r[0] = res;
    return true;
}

/* ========================================================================= */
/*  0x10052E28: CMenuSystem::GetFocusedEditableText()                        */
/* ========================================================================= */
bool decomp_menu_sys_get_focused_editable_text(Cpu *cpu) {
    uint32_t w = mem_r32(cpu->r[0] + 0x20u);
    if (w != 0 && mem_r8(w + 4u) != 0) {
        cpu->r[0] = vcall0(cpu, w, 0x3Cu);
        return true;
    }
    cpu->r[0] = 0;
    return true;
}

/* ========================================================================= */
/*  0x10052E68: CMenuSystem::OnEditComplete(const TDesC16 *new_text)         */
/* ========================================================================= */
bool decomp_menu_sys_on_edit_complete(Cpu *cpu) {
    uint32_t self     = cpu->r[0];
    uint32_t new_text = cpu->r[1];

    uint32_t w = mem_r32(self + 0x20u);
    if (w == 0 || mem_r8(w + 4u) == 0) return true;

    if (new_text == 0) {
        vcall2(cpu, mem_r32(self + 0x1Cu), 0x20u, 0x0Du, 1u);
        return true;
    }

    vcall2(cpu, mem_r32(self + 0x1Cu), 0x20u, 0x0Au, 1u);
    vcall1(cpu, mem_r32(self + 0x20u), 0x40u, new_text);

    uint32_t obs = mem_r32(self + 0x1Cu);
    if (obs != 0) {
        uint32_t top = mem_r32(mem_r32(self + 0x10u) + 4u);
        vcall2(cpu, obs, 8u, mem_r32(top + 0x10u), mem_r32(self + 0x20u));
    }
    return true;
}

/* ========================================================================= */
/*  0x1005344C: CMenuSystem::AddPage(CMenuPage *page)                        */
/* ========================================================================= */
bool decomp_menu_sys_add_page(Cpu *cpu) {
    gcall2(cpu, FN_LIST_APPEND, mem_r32(cpu->r[0] + 0x24u), cpu->r[1]);
    return true;
}

/* ========================================================================= */
/*  0x100664B8: CMenuSystem::DestroyAllPages()                               */
/* ========================================================================= */
bool decomp_menu_sys_destroy_all_pages(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    if (mem_r32(self + 0x24u) != 0) {
        while (mem_r32(mem_r32(self + 0x24u) + 4u) != 0) {
            uint32_t tail = mem_r32(mem_r32(self + 0x24u) + 4u);
            uint32_t pg = mem_r32(tail + 0x10u);
            if (pg != 0) vcall1(cpu, pg, 8u, 3u);
            tail = mem_r32(mem_r32(self + 0x24u) + 4u);
            if (tail != 0) vcall1(cpu, tail, 8u, 3u);
        }
        uint32_t list = mem_r32(self + 0x24u);
        if (list != 0) vcall1(cpu, list, 8u, 3u);
    }
    mem_w32(self + 0x24u, 0);
    mem_w32(self + 0x14u, 0);
    return true;
}

/* ========================================================================= */
/*  0x100954FC: CMenuSystem::GetPageTickCount()                              */
/* ========================================================================= */
bool decomp_menu_sys_get_page_ticks(Cpu *cpu) {
    cpu->r[0] = mem_r32(cpu->r[0] + 0x288u);
    return true;
}

/* ========================================================================= */
/*  Multiple-Inheritance Thunks for CMenuSystem (+4 mixin -> this -= 4)      */
/* ========================================================================= */
bool decomp_menu_sys_get_focused_rect_thunk(Cpu *cpu) {
    /* 0x10094F14 -> 0x10052DD0: GetFocusedRect(TRect *out) */
    uint32_t self = cpu->r[0] - 4u;
    uint32_t out  = cpu->r[1];
    uint32_t w    = mem_r32(self + 0x20u);
    if (w == 0) { cpu->r[0] = 0; return true; }

    int32_t x1 = (int32_t)mem_r32(w + 0x0Cu) + 1;
    int32_t y1 = (int32_t)mem_r32(w + 0x08u) + 1;
    int32_t x2 = x1 + (int32_t)mem_r32(w + 0x10u) - 1;
    int32_t y2 = y1 + (int32_t)mem_r32(w + 0x14u) - 1;
    mem_w32(out + 0x0u, (uint32_t)x1);
    mem_w32(out + 0x4u, (uint32_t)y1);
    mem_w32(out + 0x8u, (uint32_t)x2);
    mem_w32(out + 0xCu, (uint32_t)y2);
    cpu->r[0] = 1u;
    return true;
}

bool decomp_menu_sys_get_focused_text_thunk(Cpu *cpu) {
    /* 0x10094F1C -> 0x10052E28 */
    cpu->r[0] -= 4u;
    return decomp_menu_sys_get_focused_editable_text(cpu);
}

bool decomp_menu_sys_get_focused_edit_thunk(Cpu *cpu) {
    /* 0x10094F24 -> 0x10052F1C */
    uint32_t self = cpu->r[0] - 4u;
    uint32_t w    = mem_r32(self + 0x20u);
    cpu->r[0] = (w != 0 && mem_r8(w + 4u) != 0) ? w : 0u;
    return true;
}

bool decomp_menu_sys_on_edit_complete_thunk(Cpu *cpu) {
    /* 0x10094F74 -> 0x10052E68 */
    cpu->r[0] -= 4u;
    return decomp_menu_sys_on_edit_complete(cpu);
}

bool decomp_menu_sys_get_page_ticks_thunk(Cpu *cpu) {
    /* 0x10094F7C -> 0x100954FC */
    cpu->r[0] -= 4u;
    return decomp_menu_sys_get_page_ticks(cpu);
}
