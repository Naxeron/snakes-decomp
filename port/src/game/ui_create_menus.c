/*
 * Clean-room data-driven C decompilation of Snakes (6r45_1.app) Menu Layout
 * Builders: CMenuSystem::createMenusL (0x10053460, 53 pages),
 * createMenusPart2L (0x1005A96C, 55 pages), and createMenusPart3L
 * (0x10062A40, 11 pages) — 119 pages / 636 widgets total.
 */
#include "ui.h"
#include "../ui/menu_port_options.h"
#include "../runtime/mem.h"

#include <stddef.h>

extern void recomp_call(Cpu *cpu, uint32_t addr);

#define IMP_VEC_NEW_L           0x10092E3Cu
#define IMP_CBASE_NEW_L         0x1009317Cu
#define FN_LIST_CTOR            0x1004A108u
#define FN_LOC_GET_STR          0x1008D7F4u

#define VTBL_SELECTOR           0x1009BA14u
#define VTBL_SPRITE_EDIT        0x1009B270u
#define VTBL_SPRITE_DATE_EDIT   0x1009B214u

typedef enum {
    W_BTN_DES = 0,
    W_SELECTOR,
    W_HILITE_BTN,
    W_SIDETAB_SEL,
    W_SIDETAB_BTN,
    W_LISTBOX,
    W_KEYBIND,
    W_SLIDER,
    W_PROGBAR,
    W_LABEL,
    W_EDITLABEL_DES,
    W_EDITLABEL_WSTR,
    W_SPRITE_EDIT,
} WidgetKind;

#define WF_SELECTABLE   1u
#define WF_HIDDEN       2u
#define WF_PASS_MASK    4u
#define WF_DATE_EDIT    8u

typedef struct {
    uint8_t  kind;
    uint32_t id;
    int16_t  x, y, w, h;
    uint8_t  is_loc;
    uint32_t str_val;
    uint32_t p0, p1, p2, p3;
    uint8_t  flags;
} WidgetDesc;

typedef struct {
    uint32_t id;
    int16_t  x, y, w, h;
    uint8_t  flag;
    uint8_t  layout;
    uint16_t arr_bytes;
    uint16_t first_widget;
    uint16_t num_widgets;
} PageDesc;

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
static inline uint32_t vcall0(Cpu *cpu, uint32_t obj, uint32_t voff) {
    uint32_t fn = mem_r32(mem_r32(obj) + voff);
    return gcall1(cpu, fn, obj);
}

static uint32_t resolve_str(Cpu *cpu, uint32_t self, const WidgetDesc *wd) {
    if (wd->is_loc) {
        return gcall2(cpu, FN_LOC_GET_STR, mem_r32(self + 0x28Cu), wd->str_val);
    }
    return wd->str_val;
}

static uint32_t build_widget(Cpu *cpu, uint32_t self, const WidgetDesc *wd) {
    uint32_t obj = 0;
    uint32_t sp_save = cpu->r[13];

    switch ((WidgetKind)wd->kind) {
    case W_BTN_DES: {
        obj = gcall1(cpu, IMP_CBASE_NEW_L, 0x13Cu);
        if (obj != 0) {
            uint32_t str = resolve_str(cpu, self, wd);
            cpu->r[13] -= 0x10u;
            mem_w32(cpu->r[13] + 0x0u, (uint32_t)(int32_t)wd->w);
            mem_w32(cpu->r[13] + 0x4u, (uint32_t)(int32_t)wd->h);
            mem_w32(cpu->r[13] + 0x8u, str);
            mem_w32(cpu->r[13] + 0xCu, wd->flags & WF_SELECTABLE);
            cpu->r[0] = obj; cpu->r[1] = wd->id;
            cpu->r[2] = (uint32_t)(int32_t)wd->x; cpu->r[3] = (uint32_t)(int32_t)wd->y;
            decomp_button_ctor_des(cpu);
            obj = cpu->r[0];
            cpu->r[13] = sp_save;
        }
        if ((wd->flags & WF_HIDDEN) && obj != 0) {
            vcall0(cpu, obj, 0x10u);
        }
        break;
    }
    case W_SELECTOR: {
        obj = gcall1(cpu, IMP_CBASE_NEW_L, 0x144u);
        if (obj != 0) {
            uint32_t str = resolve_str(cpu, self, wd);
            cpu->r[13] -= 0x10u;
            mem_w32(cpu->r[13] + 0x0u, (uint32_t)(int32_t)wd->w);
            mem_w32(cpu->r[13] + 0x4u, (uint32_t)(int32_t)wd->h);
            mem_w32(cpu->r[13] + 0x8u, str);
            mem_w32(cpu->r[13] + 0xCu, wd->flags & WF_SELECTABLE);
            cpu->r[0] = obj; cpu->r[1] = wd->id;
            cpu->r[2] = (uint32_t)(int32_t)wd->x; cpu->r[3] = (uint32_t)(int32_t)wd->y;
            decomp_button_ctor_des(cpu);
            cpu->r[13] = sp_save;
            mem_w32(obj, VTBL_SELECTOR);
            mem_w32(obj + 0x13Cu, 0);
            mem_w8(obj + 0x140u, (uint8_t)wd->p0);
        }
        break;
    }
    case W_HILITE_BTN:
    case W_SIDETAB_SEL:
    case W_SIDETAB_BTN: {
        uint32_t sz = (wd->kind == W_HILITE_BTN) ? 0x13Cu :
                      (wd->kind == W_SIDETAB_SEL) ? 0x204u : 0x1FCu;
        obj = gcall1(cpu, IMP_CBASE_NEW_L, sz);
        if (obj != 0) {
            uint32_t str = resolve_str(cpu, self, wd);
            cpu->r[13] -= 0x10u;
            mem_w32(cpu->r[13] + 0x0u, (uint32_t)(int32_t)wd->w);
            mem_w32(cpu->r[13] + 0x4u, (uint32_t)(int32_t)wd->h);
            mem_w32(cpu->r[13] + 0x8u, str);
            mem_w32(cpu->r[13] + 0xCu, wd->flags & WF_SELECTABLE);
            cpu->r[0] = obj; cpu->r[1] = wd->id;
            cpu->r[2] = (uint32_t)(int32_t)wd->x; cpu->r[3] = (uint32_t)(int32_t)wd->y;
            if (wd->kind == W_HILITE_BTN) decomp_hilite_btn_ctor(cpu);
            else if (wd->kind == W_SIDETAB_SEL) decomp_sidetab_sel_ctor(cpu);
            else decomp_sidetab_btn_ctor(cpu);
            obj = cpu->r[0];
            cpu->r[13] = sp_save;
        }
        break;
    }
    case W_LISTBOX: {
        obj = gcall1(cpu, IMP_CBASE_NEW_L, 0x148u);
        if (obj != 0) {
            cpu->r[13] -= 0x10u;
            mem_w32(cpu->r[13] + 0x0u, (uint32_t)(int32_t)wd->w);
            mem_w32(cpu->r[13] + 0x4u, (uint32_t)(int32_t)wd->h);
            mem_w32(cpu->r[13] + 0x8u, wd->p0);
            mem_w32(cpu->r[13] + 0xCu, wd->flags & WF_SELECTABLE);
            cpu->r[0] = obj; cpu->r[1] = wd->id;
            cpu->r[2] = (uint32_t)(int32_t)wd->x; cpu->r[3] = (uint32_t)(int32_t)wd->y;
            decomp_listbox_ctor(cpu);
            obj = cpu->r[0];
            cpu->r[13] = sp_save;
        }
        break;
    }
    case W_KEYBIND: {
        obj = gcall1(cpu, IMP_CBASE_NEW_L, 0x164u);
        if (obj != 0) {
            uint32_t str = resolve_str(cpu, self, wd);
            cpu->r[13] -= 0x14u;
            mem_w32(cpu->r[13] + 0x00u, (uint32_t)(int32_t)wd->w);
            mem_w32(cpu->r[13] + 0x04u, (uint32_t)(int32_t)wd->h);
            mem_w32(cpu->r[13] + 0x08u, wd->p0);
            mem_w32(cpu->r[13] + 0x0Cu, str);
            mem_w32(cpu->r[13] + 0x10u, wd->flags & WF_SELECTABLE);
            cpu->r[0] = obj; cpu->r[1] = wd->id;
            cpu->r[2] = (uint32_t)(int32_t)wd->x; cpu->r[3] = (uint32_t)(int32_t)wd->y;
            decomp_keybind_ctor(cpu);
            obj = cpu->r[0];
            cpu->r[13] = sp_save;
        }
        break;
    }
    case W_SLIDER: {
        obj = gcall1(cpu, IMP_CBASE_NEW_L, 0x158u);
        if (obj != 0) {
            uint32_t str = resolve_str(cpu, self, wd);
            cpu->r[13] -= 0x20u;
            mem_w32(cpu->r[13] + 0x00u, wd->p2);
            mem_w32(cpu->r[13] + 0x04u, (uint32_t)(int32_t)wd->x);
            mem_w32(cpu->r[13] + 0x08u, (uint32_t)(int32_t)wd->y);
            mem_w32(cpu->r[13] + 0x0Cu, (uint32_t)(int32_t)wd->w);
            mem_w32(cpu->r[13] + 0x10u, (uint32_t)(int32_t)wd->h);
            mem_w32(cpu->r[13] + 0x14u, str);
            mem_w32(cpu->r[13] + 0x18u, mem_r32(self + 0x284u));
            mem_w32(cpu->r[13] + 0x1Cu, wd->flags & WF_SELECTABLE);
            cpu->r[0] = obj; cpu->r[1] = wd->id;
            cpu->r[2] = wd->p0; cpu->r[3] = wd->p1;
            decomp_slider_ctor(cpu);
            obj = cpu->r[0];
            cpu->r[13] = sp_save;
        }
        break;
    }
    case W_PROGBAR: {
        obj = gcall1(cpu, IMP_CBASE_NEW_L, 0x25Cu);
        if (obj != 0) {
            cpu->r[13] -= 0x08u;
            mem_w32(cpu->r[13] + 0x0u, (uint32_t)(int32_t)wd->y);
            mem_w32(cpu->r[13] + 0x4u, wd->p1);
            cpu->r[0] = obj; cpu->r[1] = wd->id;
            cpu->r[2] = wd->p0; cpu->r[3] = (uint32_t)(int32_t)wd->x;
            decomp_ui_progbar_ctor(cpu);
            obj = cpu->r[0];
            cpu->r[13] = sp_save;
        }
        break;
    }
    case W_LABEL: {
        obj = gcall1(cpu, IMP_CBASE_NEW_L, 0x144u);
        if (obj != 0) {
            uint32_t str = resolve_str(cpu, self, wd);
            cpu->r[13] -= 0x18u;
            mem_w32(cpu->r[13] + 0x00u, (uint32_t)(int32_t)wd->h);
            mem_w32(cpu->r[13] + 0x04u, str);
            mem_w32(cpu->r[13] + 0x08u, wd->p0);
            mem_w32(cpu->r[13] + 0x0Cu, wd->p1);
            mem_w32(cpu->r[13] + 0x10u, wd->p2);
            mem_w32(cpu->r[13] + 0x14u, wd->p3);
            cpu->r[0] = obj; cpu->r[1] = (uint32_t)(int32_t)wd->x;
            cpu->r[2] = (uint32_t)(int32_t)wd->y; cpu->r[3] = (uint32_t)(int32_t)wd->w;
            decomp_label_ctor1(cpu);
            obj = cpu->r[0];
            cpu->r[13] = sp_save;
        }
        break;
    }
    case W_EDITLABEL_DES:
    case W_EDITLABEL_WSTR: {
        obj = gcall1(cpu, IMP_CBASE_NEW_L, 0x150u);
        if (obj != 0) {
            uint32_t str = resolve_str(cpu, self, wd);
            cpu->r[13] -= 0x1Cu;
            mem_w32(cpu->r[13] + 0x00u, (uint32_t)(int32_t)wd->w);
            mem_w32(cpu->r[13] + 0x04u, (uint32_t)(int32_t)wd->h);
            mem_w32(cpu->r[13] + 0x08u, str);
            mem_w32(cpu->r[13] + 0x0Cu, wd->p0);
            mem_w32(cpu->r[13] + 0x10u, wd->p1);
            mem_w32(cpu->r[13] + 0x14u, wd->p2);
            mem_w32(cpu->r[13] + 0x18u, wd->p3);
            cpu->r[0] = obj; cpu->r[1] = wd->id;
            cpu->r[2] = (uint32_t)(int32_t)wd->x; cpu->r[3] = (uint32_t)(int32_t)wd->y;
            if (wd->kind == W_EDITLABEL_DES) decomp_editlabel_ctor_des(cpu);
            else decomp_editlabel_ctor_wstr(cpu);
            obj = cpu->r[0];
            cpu->r[13] = sp_save;
        }
        break;
    }
    case W_SPRITE_EDIT: {
        obj = gcall1(cpu, IMP_CBASE_NEW_L, 0x160u);
        if (obj != 0) {
            uint32_t str = resolve_str(cpu, self, wd);
            cpu->r[13] -= 0x1Cu;
            mem_w32(cpu->r[13] + 0x00u, (uint32_t)(int32_t)wd->w);
            mem_w32(cpu->r[13] + 0x04u, (uint32_t)(int32_t)wd->h);
            mem_w32(cpu->r[13] + 0x08u, str);
            mem_w32(cpu->r[13] + 0x0Cu, 0x1000u);
            mem_w32(cpu->r[13] + 0x10u, wd->p1);
            mem_w32(cpu->r[13] + 0x14u, 1u);
            mem_w32(cpu->r[13] + 0x18u, 0u);
            cpu->r[0] = obj; cpu->r[1] = wd->id;
            cpu->r[2] = (uint32_t)(int32_t)wd->x; cpu->r[3] = (uint32_t)(int32_t)wd->y;
            decomp_editlabel_ctor_des(cpu);
            cpu->r[13] = sp_save;

            bool is_date = (wd->flags & WF_DATE_EDIT) != 0;
            mem_w32(obj, is_date ? VTBL_SPRITE_DATE_EDIT : VTBL_SPRITE_EDIT);
            mem_w8(obj + 0x04u, 1u);
            mem_w8(obj + 0x18u, 1u);
            mem_w8(obj + 0x158u, is_date ? 1u : 0u);
            mem_w8(obj + 0x159u, 0u);
            mem_w32(obj + 0x154u, wd->p0);
            mem_w32(obj + 0x150u, is_date ? 0u : (mem_r32(self + 0x28u) + 4u));
            mem_w32(obj + 0x15Cu, 2u);
            if (wd->flags & WF_PASS_MASK) {
                cpu->r[0] = obj; cpu->r[1] = 1u;
                decomp_editlabel_set_mask(cpu);
            }
        }
        break;
    }
    }
    return obj;
}

static void build_menu_pages(Cpu *cpu, uint32_t self,
                             const PageDesc *pages, size_t npages,
                             const WidgetDesc *widgets) {
    for (size_t i = 0; i < npages; i++) {
        const PageDesc *p = &pages[i];
        if (menu_port_is_enabled() &&
            (p->id == 0x03EBu || p->id == 0x040Au || p->id == 0x03EFu || p->id == 0x03F0u || p->id == 0x0408u)) {
            continue;
        }
        uint32_t arr = gcall1(cpu, IMP_VEC_NEW_L, p->arr_bytes);
        for (uint32_t j = 0; j < p->num_widgets; j++) {
            uint32_t w = build_widget(cpu, self, &widgets[p->first_widget + j]);
            mem_w32(arr + j * 4u, w);
        }
        mem_w32(arr + p->num_widgets * 4u, 0u);

        uint32_t pg = gcall1(cpu, IMP_CBASE_NEW_L, 0x13Cu);
        if (pg != 0) {
            uint32_t sp_save = cpu->r[13];
            cpu->r[13] -= 0x14u;
            mem_w32(cpu->r[13] + 0x00u, (uint32_t)(int32_t)p->w);
            mem_w32(cpu->r[13] + 0x04u, (uint32_t)(int32_t)p->h);
            mem_w32(cpu->r[13] + 0x08u, arr);
            mem_w32(cpu->r[13] + 0x0Cu, p->flag);
            mem_w32(cpu->r[13] + 0x10u, p->layout);
            cpu->r[0] = pg; cpu->r[1] = p->id;
            cpu->r[2] = (uint32_t)(int32_t)p->x; cpu->r[3] = (uint32_t)(int32_t)p->y;
            decomp_menu_page_ctor(cpu);
            pg = cpu->r[0];
            cpu->r[13] = sp_save;
        }
        cpu->r[0] = self; cpu->r[1] = pg;
        decomp_menu_sys_add_page(cpu);
    }
}

/* ========================================================================= */
/*  Menu Layout Tables (Part 1: Main & Game Menus, 53 pages)                 */
/* ========================================================================= */
static const WidgetDesc k_widgets_part1[244] = {
    { W_BTN_DES       ,    2u,   27,   80,  120,   20, 1u, 0x5DED8009u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   15u,   27,   55,  120,   20, 1u, 0x5DED803Fu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,    5u,   27,  104,  120,   20, 1u, 0x5DED819Cu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,  109u,   27,  128,  120,   20, 1u, 0x5DED800Du, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,    3u,   27,  152,  120,   20, 1u, 0x5DED800Cu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,    6u,   27,  176,  120,   20, 1u, 0x5DED800Eu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,   37,   45,  100,   20, 1u, 0x5DED800Bu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   24u,   37,   70,  100,   20, 1u, 0x5DED8013u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   23u,   37,   95,  100,   20, 1u, 0x5DED8015u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   46u,   37,  120,  100,   20, 1u, 0x5DED809Eu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,    7u,   37,  145,  100,   20, 1u, 0x5DED81FCu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    0,  176,   20, 1u, 0x5DED8014u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   14u,   32,   85,  110,   20, 1u, 0x5DED8012u, 0x0u, 0x0u, 0x0u, 0x0u, 3u },
    { W_BTN_DES       ,    2u,   32,  110,  110,   20, 1u, 0x5DED800Au, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,    7u,   32,  135,  110,   20, 1u, 0x5DED81FCu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   60,  176,   20, 1u, 0x5DED8016u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   21u,   27,   85,  120,   20, 1u, 0x5DED8033u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,    2u,   27,  110,  120,   20, 1u, 0x5DED8034u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,    7u,   27,  135,  120,   20, 1u, 0x5DED81FCu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   30,  176,   20, 1u, 0x5DED803Eu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,    4u,   27,  105,  120,   20, 1u, 0x5DED81F7u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,  203u,   27,  155,  120,   20, 1u, 0x5DED8072u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,  195u,   27,   55,  120,   20, 1u, 0x5DED8295u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,    7u,   27,  155,  120,   20, 1u, 0x5DED81FCu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   30,  176,   20, 1u, 0x5DED81F8u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,  173u,   37,  105,  100,   20, 1u, 0x5DED8258u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   16u,   37,  105,  100,   20, 1u, 0x5DED8040u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   17u,   37,  130,  100,   20, 1u, 0x5DED8041u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   18u,   37,  130,  100,   20, 1u, 0x5DED8042u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,    7u,   37,  155,  100,   20, 1u, 0x5DED81FCu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   30,  176,   20, 1u, 0x5DED806Fu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,  135u,   27,  105,  120,   20, 1u, 0x5DED806Cu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,  204u,   27,  105,  120,   20, 1u, 0x5DED8070u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,    7u,   27,  155,  120,   20, 1u, 0x5DED81FCu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   30,  176,   20, 1u, 0x5DED806Du, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   10u,   37,   55,  100,   20, 1u, 0x5DED81FDu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   11u,   37,   80,  100,   20, 1u, 0x5DED81FEu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   30,  176,   20, 1u, 0x5DED8071u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   10u,   37,   55,  100,   20, 1u, 0x5DED81FDu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   11u,   37,   80,  100,   20, 1u, 0x5DED81FEu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8073u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8074u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   30,  176,   20, 1u, 0x5DED8071u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   10u,   37,   55,  100,   20, 1u, 0x5DED81FDu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   11u,   37,   80,  100,   20, 1u, 0x5DED81FEu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   30,  176,   20, 1u, 0x5DED8257u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   30,  176,   20, 1u, 0x5DED825Au, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_SPRITE_EDIT   ,  174u,   17,   50,  140,   20, 1u, 0x5DED8202u, 0x1Eu, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   30,  176,   20, 1u, 0x5DED8259u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_SELECTOR      ,  175u,   37,  140,  100,   20, 1u, 0x5DED817Bu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,    7u,   37,  155,  100,   20, 1u, 0x5DED81FCu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED8260u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   35,  176,   20, 1u, 0x5DED8261u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8262u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   65,  176,   20, 1u, 0x5DED8263u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   80,  176,   20, 1u, 0x5DED8264u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   95,  176,   20, 1u, 0x5DED8265u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  110,  176,   20, 1u, 0x5DED8266u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  125,  176,   20, 1u, 0x5DED8267u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  140,  176,   20, 1u, 0x5DED8268u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  155,  176,   20, 1u, 0x5DED8269u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_HILITE_BTN    ,   10u,   14,  180,   60,   20, 1u, 0x5DED81FDu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_HILITE_BTN    ,   11u,  102,  180,   60,   20, 1u, 0x5DED81FEu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED825Fu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8175u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_BTN_DES       ,   49u,   37,   75,  100,   20, 1u, 0x5DED8201u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8175u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED801Bu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   10u,   37,   55,  100,   20, 1u, 0x5DED81FDu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   11u,   37,   80,  100,   20, 1u, 0x5DED81FEu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   30,  176,   20, 1u, 0x5DED806Au, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   10u,   37,   55,  100,   20, 1u, 0x5DED81FDu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   11u,   37,   80,  100,   20, 1u, 0x5DED81FEu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   30,  176,   20, 1u, 0x5DED803Eu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   16u,   37,   55,  100,   20, 1u, 0x5DED8040u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   17u,   37,  105,  100,   20, 1u, 0x5DED8041u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,    7u,   37,  155,  100,   20, 1u, 0x5DED81FCu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_KEYBIND       ,   51u,   12,    0,  151,   15, 1u, 0x5DED804Cu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_KEYBIND       ,   52u,   12,   19,  151,   15, 1u, 0x5DED804Du, 0x1u, 0x0u, 0x0u, 0x0u, 1u },
    { W_KEYBIND       ,   53u,   12,   38,  151,   15, 1u, 0x5DED804Eu, 0x2u, 0x0u, 0x0u, 0x0u, 1u },
    { W_KEYBIND       ,   56u,   12,   57,  151,   15, 1u, 0x5DED8051u, 0x5u, 0x0u, 0x0u, 0x0u, 1u },
    { W_KEYBIND       ,   54u,   12,   76,  151,   15, 1u, 0x5DED804Fu, 0x3u, 0x0u, 0x0u, 0x0u, 1u },
    { W_KEYBIND       ,   59u,   12,   95,  151,   15, 1u, 0x5DED8054u, 0x8u, 0x0u, 0x0u, 0x0u, 1u },
    { W_KEYBIND       ,   57u,   12,  114,  151,   15, 1u, 0x5DED8052u, 0x6u, 0x0u, 0x0u, 0x0u, 1u },
    { W_KEYBIND       ,   58u,   12,  133,  151,   15, 1u, 0x5DED8053u, 0x7u, 0x0u, 0x0u, 0x0u, 1u },
    { W_KEYBIND       ,   55u,   12,  152,  151,   15, 1u, 0x5DED8050u, 0x4u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   28u,   37,  171,  100,   15, 1u, 0x5DED8055u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   12u,   37,  190,  100,   15, 1u, 0x5DED8056u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   30,  176,   20, 1u, 0x5DED8057u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   29u,   37,   55,  100,   20, 1u, 0x5DED8059u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   30u,   37,   80,  100,   20, 1u, 0x5DED805Au, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   31u,   37,  105,  100,   20, 1u, 0x5DED805Bu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   32u,   37,  130,  100,   20, 1u, 0x5DED805Cu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   33u,   37,  155,  100,   20, 1u, 0x5DED805Du, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,    7u,   37,  155,  100,   20, 1u, 0x5DED81FCu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,   22,   46,  128,   20, 1u, 0x5DED805Eu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_SLIDER        ,   34u,   22,  118,  128,   20, 1u, 0x5DED8060u, 0x1000u, 0x8000u, 0x1000u, 0x0u, 1u },
    { W_SLIDER        ,   35u,   22,  118,  128,   20, 1u, 0x5DED8061u, 0x1000u, 0x8000u, 0x1000u, 0x0u, 1u },
    { W_SLIDER        ,   36u,   22,  118,  128,   20, 1u, 0x5DED8062u, 0x1000u, 0x8000u, 0x1000u, 0x0u, 1u },
    { W_BTN_DES       ,   12u,   22,  142,  128,   20, 1u, 0x5DED8063u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_EDITLABEL_DES ,  136u,    0,    0,  176,   20, 1u, 0x5DED800Du, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,   10,   29,   10,   20, 1u, 0x5DED82DDu, 0x1000u, 0xC11u, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,   10,   60,   10,   20, 1u, 0x5DED82DEu, 0x1000u, 0xC22u, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,   10,   91,   10,   20, 1u, 0x5DED82DFu, 0x1000u, 0xC33u, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,   10,  122,   10,   20, 1u, 0x5DED82E0u, 0x1000u, 0xC44u, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,   10,  153,   10,   20, 1u, 0x5DED82E1u, 0x1000u, 0xC55u, 0x0u, 0x0u, 0u },
    { W_EDITLABEL_WSTR,  114u,   26,   29,   80,   20, 0u, 0x10099800u, 0x1000u, 0xC00u, 0x2u, 0x0u, 0u },
    { W_EDITLABEL_WSTR,  115u,   26,   60,   80,   20, 0u, 0x10099800u, 0x1000u, 0xC11u, 0x2u, 0x0u, 0u },
    { W_EDITLABEL_WSTR,  116u,   26,   91,   80,   20, 0u, 0x10099800u, 0x1000u, 0xC22u, 0x2u, 0x0u, 0u },
    { W_EDITLABEL_WSTR,  117u,   26,  122,   80,   20, 0u, 0x10099800u, 0x1000u, 0xC33u, 0x2u, 0x0u, 0u },
    { W_EDITLABEL_WSTR,  118u,   26,  153,   80,   20, 0u, 0x10099800u, 0x1000u, 0xC44u, 0x2u, 0x0u, 0u },
    { W_EDITLABEL_WSTR,  124u,  104,   23,   70,   20, 0u, 0x10099800u, 0x1000u, 0x484u, 0x0u, 0x0u, 0u },
    { W_EDITLABEL_WSTR,  125u,  104,   54,   70,   20, 0u, 0x10099800u, 0x1000u, 0x585u, 0x0u, 0x0u, 0u },
    { W_EDITLABEL_WSTR,  126u,  104,   85,   70,   20, 0u, 0x10099800u, 0x1000u, 0x686u, 0x0u, 0x0u, 0u },
    { W_EDITLABEL_WSTR,  127u,  104,  116,   70,   20, 0u, 0x10099800u, 0x1000u, 0x787u, 0x0u, 0x0u, 0u },
    { W_EDITLABEL_WSTR,  128u,  104,  147,   70,   20, 0u, 0x10099800u, 0x1000u, 0x888u, 0x0u, 0x0u, 0u },
    { W_EDITLABEL_WSTR,  119u,  104,   35,   70,   20, 0u, 0x10099800u, 0x1000u, 0x44Eu, 0x0u, 0x0u, 0u },
    { W_EDITLABEL_WSTR,  120u,  104,   66,   70,   20, 0u, 0x10099800u, 0x1000u, 0x55Eu, 0x0u, 0x0u, 0u },
    { W_EDITLABEL_WSTR,  121u,  104,   97,   70,   20, 0u, 0x10099800u, 0x1000u, 0x66Eu, 0x0u, 0x0u, 0u },
    { W_EDITLABEL_WSTR,  122u,  104,  128,   70,   20, 0u, 0x10099800u, 0x1000u, 0x77Eu, 0x0u, 0x0u, 0u },
    { W_EDITLABEL_WSTR,  123u,  104,  159,   70,   20, 0u, 0x10099800u, 0x1000u, 0x88Eu, 0x0u, 0x0u, 0u },
    { W_BTN_DES       ,    7u,   37,  186,  100,   20, 1u, 0x5DED8091u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8077u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   14u,   37,   80,  100,   20, 1u, 0x5DED8078u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,    3u,   37,   80,  100,   20, 1u, 0x5DED8079u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   46u,   37,   80,  100,   20, 1u, 0x5DED809Eu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   13u,   37,  110,  100,   20, 1u, 0x5DED807Au, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8077u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8084u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_EDITLABEL_DES ,   68u,    0,   20,  176,   20, 1u, 0x5DED8094u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_BTN_DES       ,   14u,   37,   80,  100,   20, 1u, 0x5DED8078u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,    3u,   37,   80,  100,   20, 1u, 0x5DED8079u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   46u,   37,   80,  100,   20, 1u, 0x5DED809Eu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   13u,   37,  110,  100,   20, 1u, 0x5DED807Au, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8085u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_EDITLABEL_DES ,   68u,    0,   20,  176,   20, 1u, 0x5DED8094u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8086u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_BTN_DES       ,   49u,   37,   75,  100,   20, 1u, 0x5DED8201u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8087u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_EDITLABEL_DES ,   68u,    0,   20,  176,   20, 1u, 0x5DED8094u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8088u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_BTN_DES       ,   49u,   37,   75,  100,   20, 1u, 0x5DED8201u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_EDITLABEL_DES ,  207u,    0,    0,  176,   20, 1u, 0x5DED8095u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_EDITLABEL_DES ,  208u,    0,    0,  176,   20, 1u, 0x5DED82E2u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_EDITLABEL_DES ,   68u,    0,   20,  176,   20, 1u, 0x5DED8094u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LISTBOX       ,   64u,   17,   44,  140,  100, 0u, 0x00000000u, 0x5u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   65u,   17,  148,  140,   20, 1u, 0x5DED8092u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_EDITLABEL_DES ,   66u,   17,  148,  140,   20, 1u, 0x5DED8093u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   37u,   17,  172,  140,   20, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8083u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   37u,   37,   75,  100,   20, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8082u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   37u,   37,   75,  100,   20, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8035u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8036u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_BTN_DES       ,   49u,   37,   75,  100,   20, 1u, 0x5DED8201u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8037u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8038u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_BTN_DES       ,   49u,   37,   75,  100,   20, 1u, 0x5DED8201u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8039u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED803Au, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_BTN_DES       ,   49u,   37,   75,  100,   20, 1u, 0x5DED8201u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED803Bu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED803Cu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED803Du, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_BTN_DES       ,   37u,   37,   75,  100,   20, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED808Bu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   37u,   37,   75,  100,   20, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED808Cu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED808Cu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8089u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   37u,   37,   75,  100,   20, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED808Au, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   37u,   37,   75,  100,   20, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   25,  176,   20, 1u, 0x5DED817Au, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_EDITLABEL_WSTR,  206u,    0,   65,  176,   20, 0u, 0x10099800u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_EDITLABEL_WSTR,   80u,    0,   65,  176,   20, 0u, 0x10099800u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_EDITLABEL_WSTR,   81u,    0,   65,  176,   20, 0u, 0x10099800u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_EDITLABEL_WSTR,  206u,    0,   65,  176,   20, 0u, 0x10099800u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_SELECTOR      ,   84u,   37,  140,  100,   20, 1u, 0x5DED817Bu, 0x1u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,    7u,   37,  180,  100,   20, 1u, 0x5DED81FCu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    0,  176,   18, 1u, 0x5DED8018u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_SELECTOR      ,   81u,   17,   33,  140,   18, 1u, 0x5DED8202u, 0x1u, 0x0u, 0x0u, 0x0u, 1u },
    { W_EDITLABEL_WSTR,   82u,    0,   51,  176,   18, 0u, 0x10099800u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_EDITLABEL_WSTR,   83u,    0,   69,  176,   18, 0u, 0x10099800u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  104,  176,   18, 1u, 0x5DED8291u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_SELECTOR      ,  176u,   17,  124,  140,   18, 1u, 0x5DED8202u, 0x1u, 0x0u, 0x0u, 0x0u, 1u },
    { W_EDITLABEL_DES ,  194u,    0,  160,  176,   20, 1u, 0x5DED808Au, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,    2u,   37,  160,  100,   18, 1u, 0x5DED8009u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   37u,   37,  184,  100,   18, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   20,  176,   20, 1u, 0x5DED8019u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_EDITLABEL_DES ,   38u,    9,   55,   81,   18, 1u, 0x5DED807Cu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_SIDETAB_SEL   ,  177u,  105,   55,   62,   18, 1u, 0x5DED8044u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_SIDETAB_BTN   ,  182u,  105,   55,   62,   18, 1u, 0x5DED8047u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_SIDETAB_BTN   ,  186u,  105,   55,   62,   18, 1u, 0x5DED804Au, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_EDITLABEL_DES ,   39u,    9,   75,   81,   18, 1u, 0x5DED807Du, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_SIDETAB_SEL   ,  178u,  105,   75,   62,   18, 1u, 0x5DED8044u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_SIDETAB_BTN   ,  183u,  105,   75,   62,   18, 1u, 0x5DED8047u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_SIDETAB_BTN   ,  187u,  105,   75,   62,   18, 1u, 0x5DED804Au, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_EDITLABEL_DES ,   40u,    9,   95,   81,   18, 1u, 0x5DED807Eu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_SIDETAB_SEL   ,  179u,  105,   95,   62,   18, 1u, 0x5DED8044u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_SIDETAB_BTN   ,  184u,  105,   95,   62,   18, 1u, 0x5DED8047u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_SIDETAB_BTN   ,  188u,  105,   95,   62,   18, 1u, 0x5DED804Au, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_EDITLABEL_DES ,   41u,    9,  115,   81,   18, 1u, 0x5DED807Fu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_SIDETAB_SEL   ,  180u,  105,  115,   62,   18, 1u, 0x5DED8044u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_SIDETAB_BTN   ,  185u,  105,  115,   62,   18, 1u, 0x5DED8047u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_SIDETAB_BTN   ,  189u,  105,  115,   62,   18, 1u, 0x5DED804Au, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_EDITLABEL_DES ,  193u,    0,  150,  176,   18, 1u, 0x5DED8083u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,    2u,   37,  150,  100,   18, 1u, 0x5DED8009u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   37u,   37,  170,  100,   18, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   20,  176,   20, 1u, 0x5DED801Cu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_EDITLABEL_DES ,   38u,    0,   55,  176,   18, 1u, 0x5DED807Cu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   20,  176,   20, 1u, 0x5DED801Du, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_BTN_DES       ,   10u,   37,   55,  100,   20, 1u, 0x5DED81FDu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   11u,   37,   80,  100,   20, 1u, 0x5DED81FEu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   20,  176,   20, 1u, 0x5DED801Eu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_EDITLABEL_DES ,   38u,    0,   55,  176,   18, 1u, 0x5DED807Cu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   20,  176,   20, 1u, 0x5DED801Fu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_BTN_DES       ,   10u,   37,   55,  100,   20, 1u, 0x5DED81FDu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   11u,   37,   80,  100,   20, 1u, 0x5DED81FEu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   20,  176,   20, 1u, 0x5DED801Au, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   10u,   37,   55,  100,   20, 1u, 0x5DED81FDu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   11u,   37,   80,  100,   20, 1u, 0x5DED81FEu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   20,  176,   20, 1u, 0x5DED8021u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   10u,   37,   55,  100,   20, 1u, 0x5DED81FDu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   11u,   37,   80,  100,   20, 1u, 0x5DED81FEu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   20,  176,   20, 1u, 0x5DED8020u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   10u,   37,   55,  100,   20, 1u, 0x5DED81FDu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   11u,   37,   80,  100,   20, 1u, 0x5DED81FEu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED8173u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   35,  176,   20, 1u, 0x5DED8174u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_EDITLABEL_DES ,   76u,    0,   65,  176,   20, 1u, 0x5DED8174u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_EDITLABEL_DES ,   75u,    0,   95,  176,   20, 1u, 0x5DED8174u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   13u,   37,  125,  100,   20, 1u, 0x5DED807Au, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8272u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_EDITLABEL_DES ,  172u,    0,   30,  176,   20, 1u, 0x5DED8274u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_EDITLABEL_DES ,  171u,    0,   50,  176,   20, 0u, 0x00000000u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_PROGBAR       ,  170u,   15,  105,    0,    0, 0u, 0x00000000u, 0x400000u, 0xFF0u, 0x0u, 0x0u, 0u },
    { W_BTN_DES       ,   37u,   37,  172,  100,   20, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8273u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,    7u,   37,  135,  100,   20, 1u, 0x5DED81FCu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8275u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,    7u,   37,  135,  100,   20, 1u, 0x5DED81FCu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8011u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
};

static const PageDesc k_pages_part1[53] = {
    { 0x03E8u,   0,   0, 176, 208, 0u, 2u,  28u,   0u,  6u },
    { 0x03E9u,   0,   0, 176, 208, 0u, 2u,  24u,   6u,  5u },
    { 0x0407u,   0,   0, 176, 208, 0u, 2u,  20u,  11u,  4u },
    { 0x0408u,   0,   0, 176, 208, 0u, 2u,  20u,  15u,  4u },
    { 0x03EAu,   0,   0, 176, 208, 0u, 2u,  24u,  19u,  5u },
    { 0x03EBu,   0,   0, 176, 208, 0u, 2u,  28u,  24u,  6u },
    { 0x0454u,   0,   0, 176, 208, 0u, 2u,  20u,  30u,  4u },
    { 0x0409u,   0,   0, 176, 208, 0u, 2u,  16u,  34u,  3u },
    { 0x0455u,   0,   0, 176, 208, 0u, 2u,  16u,  37u,  3u },
    { 0x0456u,   0,   0, 176, 208, 0u, 2u,  12u,  40u,  2u },
    { 0x0455u,   0,   0, 176, 208, 0u, 2u,  16u,  42u,  3u },
    { 0x0442u,   0,   0, 176, 208, 0u, 2u,  28u,  45u,  6u },
    { 0x0443u,   0,   0, 176, 208, 0u, 1u,  52u,  51u, 12u },
    { 0x0444u,   0,   0, 176, 208, 0u, 2u,   8u,  63u,  1u },
    { 0x045Fu,   0,   0, 176, 208, 0u, 2u,  12u,  64u,  2u },
    { 0x0460u,   0,   0, 176, 208, 0u, 2u,   8u,  66u,  1u },
    { 0x0453u,   0,   0, 176, 208, 0u, 2u,  16u,  67u,  3u },
    { 0x0445u,   0,   0, 176, 208, 0u, 2u,  16u,  70u,  3u },
    { 0x040Au,   0,   0, 176, 208, 0u, 2u,  20u,  73u,  4u },
    { 0x03EEu,   0,   0, 176, 208, 0u, 1u,  52u,  77u, 11u },
    { 0x03EFu,   0,   0, 176, 208, 0u, 2u,  32u,  88u,  7u },
    { 0x03F0u,   0,   0, 176, 208, 0u, 2u,  24u,  95u,  5u },
    { 0x0419u,   0,   0, 176, 208, 0u, 1u,  92u, 100u, 22u },
    { 0x03F1u,   0,   0, 176, 208, 0u, 2u,  24u, 122u,  5u },
    { 0x045Cu,   0,   0, 176, 208, 0u, 2u,  32u, 127u,  7u },
    { 0x045Du,   0,   0, 176, 208, 0u, 2u,  20u, 134u,  4u },
    { 0x045Eu,   0,   0, 176, 208, 0u, 2u,  20u, 138u,  4u },
    { 0x040Bu,   0,   0, 176, 208, 0u, 1u,  32u, 142u,  7u },
    { 0x03F3u,   0,   0, 176, 208, 0u, 2u,  12u, 149u,  2u },
    { 0x03F2u,   0,   0, 176, 208, 0u, 2u,  12u, 151u,  2u },
    { 0x0452u,   0,   0, 176, 208, 0u, 2u,  16u, 153u,  3u },
    { 0x0459u,   0,   0, 176, 208, 0u, 2u,  16u, 156u,  3u },
    { 0x045Bu,   0,   0, 176, 208, 0u, 2u,  16u, 159u,  3u },
    { 0x045Au,   0,   0, 176, 208, 0u, 2u,  20u, 162u,  4u },
    { 0x040Cu,   0,   0, 176, 208, 0u, 2u,  12u, 166u,  2u },
    { 0x03F4u,   0,   0, 176, 208, 0u, 2u,   8u, 168u,  1u },
    { 0x03F5u,   0,   0, 176, 208, 0u, 2u,   8u, 169u,  1u },
    { 0x03F6u,   0,   0, 176, 208, 0u, 2u,  12u, 170u,  2u },
    { 0x03F7u,   0,   0, 176, 208, 0u, 2u,  12u, 172u,  2u },
    { 0x0410u,   0,   0, 176, 208, 0u, 2u,  32u, 174u,  7u },
    { 0x040Eu,   0,   0, 176, 208, 0u, 1u,  44u, 181u,  9u },
    { 0x040Du,   0,   0, 176, 208, 0u, 1u,  84u, 190u, 20u },
    { 0x0457u,   0,   0, 176, 208, 0u, 2u,  24u, 210u,  5u },
    { 0x0458u,   0,   0, 176, 208, 0u, 2u,  24u, 215u,  5u },
    { 0x0451u,   0,   0, 176, 208, 0u, 2u,  16u, 220u,  3u },
    { 0x03F9u,   0,   0, 176, 208, 0u, 2u,  20u, 223u,  3u },
    { 0x03FAu,   0,   0, 176, 208, 0u, 2u,  16u, 226u,  3u },
    { 0x040Fu,   0,   0, 176, 208, 0u, 2u,  24u, 229u,  5u },
    { 0x043Eu,   0,   0, 176, 208, 0u, 2u,   8u, 234u,  1u },
    { 0x0440u,   0,   0, 176, 208, 0u, 2u,  20u, 235u,  4u },
    { 0x043Fu,   0,   0, 176, 208, 0u, 2u,  12u, 239u,  2u },
    { 0x0441u,   0,   0, 176, 208, 0u, 2u,  12u, 241u,  2u },
    { 0x0461u,   0,   0, 176, 208, 0u, 2u,   8u, 243u,  1u },
};

/* ========================================================================= */
/*  Menu Layout Tables (Part 2: Arena Online Menus, 55 pages)                */
/* ========================================================================= */
static const WidgetDesc k_widgets_part2[261] = {
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED81BFu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,  154u,   17,  176,  140,   20, 1u, 0x5DED81AAu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   88u,   17,  176,  140,   20, 1u, 0x5DED81ACu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   93u,   17,  176,  140,   20, 1u, 0x5DED81BEu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,    7u,   17,  176,  140,   20, 1u, 0x5DED81FCu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED81BFu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,  150u,   27,  176,  120,   20, 1u, 0x5DED81FFu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,  151u,   27,  176,  120,   20, 1u, 0x5DED8200u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,    7u,   27,  176,  120,   20, 1u, 0x5DED81FCu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,   37,    5,  100,   20, 1u, 0x5DED81BFu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,   37,   30,  100,   20, 1u, 0x5DED81A0u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_SPRITE_EDIT   ,  152u,   17,   50,  140,   20, 0u, 0x00000000u, 0x19u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,   37,   70,  100,   20, 1u, 0x5DED81A1u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_SPRITE_EDIT   ,  153u,   17,   90,  140,   20, 0u, 0x00000000u, 0x19u, 0xFFFu, 0x0u, 0x0u, 4u },
    { W_BTN_DES       ,  155u,   17,  120,  140,   20, 1u, 0x5DED819Fu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,  154u,   17,  150,  140,   20, 1u, 0x5DED819Eu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,    7u,   27,  180,  120,   20, 1u, 0x5DED81FCu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED81C0u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   30,  176,   20, 1u, 0x5DED8206u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_SPRITE_EDIT   ,  156u,   17,   50,  140,   20, 1u, 0x5DED8202u, 0x19u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   80,  176,   20, 1u, 0x5DED8207u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_SPRITE_EDIT   ,  157u,   17,  100,  140,   20, 1u, 0x5DED8202u, 0x19u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  130,  176,   20, 1u, 0x5DED8208u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_SPRITE_EDIT   ,  158u,   17,  150,  140,   20, 1u, 0x5DED8202u, 0x19u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_HILITE_BTN    ,   47u,   14,  180,   60,   20, 1u, 0x5DED81FAu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_HILITE_BTN    ,   48u,  102,  180,   60,   20, 1u, 0x5DED81FBu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED81C0u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   40,  176,   20, 1u, 0x5DED8209u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   60,  176,   20, 1u, 0x5DED8204u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_SPRITE_EDIT   ,  159u,   17,   80,  140,   20, 1u, 0x5DED8203u, 0x40u, 0xFFFu, 0x0u, 0x0u, 8u },
    { W_LABEL         ,    0u,    0,  110,  176,   20, 1u, 0x5DED820Cu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_SPRITE_EDIT   ,  162u,   17,  130,  140,   20, 1u, 0x5DED8202u, 0x32u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_HILITE_BTN    ,   47u,   14,  180,   60,   20, 1u, 0x5DED81FAu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_HILITE_BTN    ,   48u,  102,  180,   60,   20, 1u, 0x5DED81FBu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED822Eu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   25,  176,   20, 1u, 0x5DED822Fu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   40,  176,   20, 1u, 0x5DED8230u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   55,  176,   20, 1u, 0x5DED8231u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   70,  176,   20, 1u, 0x5DED8232u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   85,  176,   20, 1u, 0x5DED8233u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  100,  176,   20, 1u, 0x5DED8234u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  115,  176,   20, 1u, 0x5DED8235u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  130,  176,   20, 1u, 0x5DED8236u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_BTN_DES       ,    7u,   57,  180,   60,   20, 1u, 0x5DED81FCu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8240u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,    7u,   37,  125,  100,   20, 1u, 0x5DED81FCu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8241u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,    7u,   37,  125,  100,   20, 1u, 0x5DED81FCu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED81C0u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED820Au, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_SPRITE_EDIT   ,  160u,   17,   70,  140,   20, 1u, 0x5DED8202u, 0x19u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  100,  176,   20, 1u, 0x5DED820Bu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_SPRITE_EDIT   ,  161u,   17,  120,  140,   20, 1u, 0x5DED8202u, 0x19u, 0xFFFu, 0x0u, 0x0u, 4u },
    { W_HILITE_BTN    ,   47u,   14,  180,   60,   20, 1u, 0x5DED81FAu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_HILITE_BTN    ,   48u,  102,  180,   60,   20, 1u, 0x5DED81FBu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED81C0u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   30,  176,   20, 1u, 0x5DED823Cu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_SPRITE_EDIT   ,  164u,   17,   50,  140,   20, 1u, 0x5DED8202u, 0xFu, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   80,  176,   20, 1u, 0x5DED823Du, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_SPRITE_EDIT   ,  165u,   17,  100,  140,   20, 1u, 0x5DED8202u, 0xFu, 0xFFFu, 0x0u, 0x0u, 4u },
    { W_LABEL         ,    0u,    0,  130,  176,   20, 1u, 0x5DED823Eu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_SPRITE_EDIT   ,  166u,   17,  150,  140,   20, 1u, 0x5DED8202u, 0x40u, 0xFFFu, 0x0u, 0x0u, 4u },
    { W_HILITE_BTN    ,  163u,   14,  180,   60,   20, 1u, 0x5DED820Du, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_HILITE_BTN    ,   48u,  102,  180,   60,   20, 1u, 0x5DED81FBu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED821Au, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   25,  176,   20, 1u, 0x5DED821Bu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   40,  176,   20, 1u, 0x5DED821Cu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   55,  176,   20, 1u, 0x5DED821Du, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   70,  176,   20, 1u, 0x5DED821Eu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   85,  176,   20, 1u, 0x5DED821Fu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  100,  176,   20, 1u, 0x5DED8220u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  115,  176,   20, 1u, 0x5DED8221u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  130,  176,   20, 1u, 0x5DED8222u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  145,  176,   20, 1u, 0x5DED8223u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_BTN_DES       ,    7u,   57,  180,   60,   20, 1u, 0x5DED81FCu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED823Fu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   25,  176,   20, 1u, 0x5DED8225u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   40,  176,   20, 1u, 0x5DED8226u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   55,  176,   20, 1u, 0x5DED8227u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   70,  176,   20, 1u, 0x5DED8228u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   85,  176,   20, 1u, 0x5DED8229u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  100,  176,   20, 1u, 0x5DED822Au, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  115,  176,   20, 1u, 0x5DED822Bu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  130,  176,   20, 1u, 0x5DED822Cu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  145,  176,   20, 1u, 0x5DED822Du, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_BTN_DES       ,    7u,   57,  180,   60,   20, 1u, 0x5DED81FCu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED823Fu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,    7u,   37,  125,  100,   20, 1u, 0x5DED81FCu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED81C0u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED820Eu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED820Fu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED8210u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED8211u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED8212u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED8213u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   49u,   57,  180,   60,   20, 1u, 0x5DED8201u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED81C0u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED8214u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_EDITLABEL_DES ,  167u,    0,    5,  176,   20, 1u, 0x5DED8215u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_EDITLABEL_DES ,  168u,    0,    5,  176,   20, 1u, 0x5DED8216u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED8217u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED8218u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED8219u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   49u,   57,  180,   60,   20, 1u, 0x5DED8201u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   30,  176,   20, 1u, 0x5DED81CAu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   10u,   37,   55,  100,   20, 1u, 0x5DED81FDu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   11u,   37,   80,  100,   20, 1u, 0x5DED81FEu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,    7u,   37,  176,  100,   20, 1u, 0x5DED81FCu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED81C1u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,  197u,   37,  176,  100,   20, 1u, 0x5DED81C6u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,  198u,   37,  176,  100,   20, 1u, 0x5DED81C7u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,  201u,   37,  176,  100,   20, 1u, 0x5DED81C5u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,    7u,   37,  176,  100,   20, 1u, 0x5DED81FCu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED81C1u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,  197u,   37,  176,  100,   20, 1u, 0x5DED81C6u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,  198u,   37,  176,  100,   20, 1u, 0x5DED81C7u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,    7u,   37,  176,  100,   20, 1u, 0x5DED81FCu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED81C1u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,  199u,   37,  176,  100,   20, 1u, 0x5DED81C8u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,  200u,   37,  176,  100,   20, 1u, 0x5DED81C9u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,    7u,   37,  176,  100,   20, 1u, 0x5DED81FCu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_EDITLABEL_DES ,  136u,    0,    7,  176,   20, 1u, 0x5DED81BDu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_EDITLABEL_DES ,   92u,    0,   31,  176,   20, 1u, 0x5DED81BDu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_EDITLABEL_WSTR,  104u,    6,   58,   26,   15, 0u, 0x10099800u, 0x1000u, 0xFFFu, 0x1u, 0x1u, 0u },
    { W_EDITLABEL_WSTR,  105u,    6,   76,   26,   15, 0u, 0x10099800u, 0x1000u, 0xFFFu, 0x1u, 0x1u, 0u },
    { W_EDITLABEL_WSTR,  106u,    6,   94,   26,   15, 0u, 0x10099800u, 0x1000u, 0xFFFu, 0x1u, 0x1u, 0u },
    { W_EDITLABEL_WSTR,  107u,    6,  112,   26,   15, 0u, 0x10099800u, 0x1000u, 0xFFFu, 0x1u, 0x1u, 0u },
    { W_EDITLABEL_WSTR,  108u,    6,  130,   26,   15, 0u, 0x10099800u, 0x1000u, 0xFFFu, 0x1u, 0x1u, 0u },
    { W_EDITLABEL_WSTR,   94u,   35,   58,   66,   15, 0u, 0x10099800u, 0x1000u, 0xFFFu, 0x1u, 0x1u, 0u },
    { W_EDITLABEL_WSTR,   95u,   35,   76,   66,   15, 0u, 0x10099800u, 0x1000u, 0xFFFu, 0x1u, 0x1u, 0u },
    { W_EDITLABEL_WSTR,   96u,   35,   94,   66,   15, 0u, 0x10099800u, 0x1000u, 0xFFFu, 0x1u, 0x1u, 0u },
    { W_EDITLABEL_WSTR,   97u,   35,  112,   66,   15, 0u, 0x10099800u, 0x1000u, 0xFFFu, 0x1u, 0x1u, 0u },
    { W_EDITLABEL_WSTR,   98u,   35,  130,   66,   15, 0u, 0x10099800u, 0x1000u, 0xFFFu, 0x1u, 0x1u, 0u },
    { W_EDITLABEL_WSTR,   99u,  100,   58,   70,   15, 0u, 0x10099800u, 0x1000u, 0xFFFu, 0x1u, 0x2u, 0u },
    { W_EDITLABEL_WSTR,  100u,  100,   76,   70,   15, 0u, 0x10099800u, 0x1000u, 0xFFFu, 0x1u, 0x2u, 0u },
    { W_EDITLABEL_WSTR,  101u,  100,   94,   70,   15, 0u, 0x10099800u, 0x1000u, 0xFFFu, 0x1u, 0x2u, 0u },
    { W_EDITLABEL_WSTR,  102u,  100,  112,   70,   15, 0u, 0x10099800u, 0x1000u, 0xFFFu, 0x1u, 0x2u, 0u },
    { W_EDITLABEL_WSTR,  103u,  100,  130,   70,   15, 0u, 0x10099800u, 0x1000u, 0xFFFu, 0x1u, 0x2u, 0u },
    { W_HILITE_BTN    ,  113u,   14,  184,   60,   20, 1u, 0x5DED81FAu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_HILITE_BTN    ,    7u,  102,  184,   60,   20, 1u, 0x5DED81FCu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED81CFu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   25,  176,   20, 1u, 0x5DED81D0u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   40,  176,   20, 1u, 0x5DED81D1u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   55,  176,   20, 1u, 0x5DED81D2u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   70,  176,   20, 1u, 0x5DED81D3u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   85,  176,   20, 1u, 0x5DED81D4u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  100,  176,   20, 1u, 0x5DED81D5u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  115,  176,   20, 1u, 0x5DED81D6u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  130,  176,   20, 1u, 0x5DED81D7u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  145,  176,   20, 1u, 0x5DED81D8u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_HILITE_BTN    ,   47u,   14,  180,   60,   20, 1u, 0x5DED81FAu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_HILITE_BTN    ,    7u,  102,  180,   60,   20, 1u, 0x5DED81FCu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED81D9u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   25,  176,   20, 1u, 0x5DED81DAu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   40,  176,   20, 1u, 0x5DED81DBu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   55,  176,   20, 1u, 0x5DED81DCu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   70,  176,   20, 1u, 0x5DED81DDu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   85,  176,   20, 1u, 0x5DED81DEu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  100,  176,   20, 1u, 0x5DED81DFu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  115,  176,   20, 1u, 0x5DED81E0u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  130,  176,   20, 1u, 0x5DED81E1u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  145,  176,   20, 1u, 0x5DED81E2u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_HILITE_BTN    ,   47u,   14,  180,   60,   20, 1u, 0x5DED81FAu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_HILITE_BTN    ,    7u,  102,  180,   60,   20, 1u, 0x5DED81FCu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED81E3u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   25,  176,   20, 1u, 0x5DED81E4u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   40,  176,   20, 1u, 0x5DED81E5u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   55,  176,   20, 1u, 0x5DED81E6u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   70,  176,   20, 1u, 0x5DED81E7u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   85,  176,   20, 1u, 0x5DED81E8u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  100,  176,   20, 1u, 0x5DED81E9u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  115,  176,   20, 1u, 0x5DED81EAu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  130,  176,   20, 1u, 0x5DED81EBu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  145,  176,   20, 1u, 0x5DED81ECu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_HILITE_BTN    ,   49u,   14,  180,   60,   20, 1u, 0x5DED8201u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_HILITE_BTN    ,   48u,  102,  180,   60,   20, 1u, 0x5DED81FBu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED81EDu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   25,  176,   20, 1u, 0x5DED81EEu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   40,  176,   20, 1u, 0x5DED81EFu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   55,  176,   20, 1u, 0x5DED81F0u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   70,  176,   20, 1u, 0x5DED81F1u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   85,  176,   20, 1u, 0x5DED81F2u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  100,  176,   20, 1u, 0x5DED81F3u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  115,  176,   20, 1u, 0x5DED81F4u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  130,  176,   20, 1u, 0x5DED81F5u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  145,  176,   20, 1u, 0x5DED81F6u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_HILITE_BTN    ,   10u,   14,  180,   60,   20, 1u, 0x5DED81FDu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_HILITE_BTN    ,   11u,  102,  180,   60,   20, 1u, 0x5DED81FEu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED81C3u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   35,  176,   20, 1u, 0x5DED81A2u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_BTN_DES       ,   49u,   30,  184,  114,   20, 1u, 0x5DED8201u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED81C3u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_EDITLABEL_WSTR,  169u,    0,   35,  176,   20, 0u, 0x10099800u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_BTN_DES       ,   49u,   30,  184,  114,   20, 1u, 0x5DED8201u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED81C4u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   10u,   37,  135,  100,   20, 1u, 0x5DED81FDu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_BTN_DES       ,   11u,   37,  135,  100,   20, 1u, 0x5DED81FEu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8243u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   37u,   37,  125,  100,   20, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8244u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   37u,   37,  125,  100,   20, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8245u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   37u,   37,  125,  100,   20, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8246u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   37u,   37,  125,  100,   20, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8248u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   37u,   37,  125,  100,   20, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED81CBu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   37u,   37,  125,  100,   20, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED81CCu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   37u,   37,  125,  100,   20, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED81CDu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   37u,   37,  125,  100,   20, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED81CEu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   37u,   37,  125,  100,   20, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8249u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_PROGBAR       ,  202u,   15,  105,    0,    0, 0u, 0x00000000u, 0x400000u, 0xFF0u, 0x0u, 0x0u, 0u },
    { W_BTN_DES       ,   37u,   37,  125,  100,   20, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED824Bu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   37u,   37,  125,  100,   20, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED824Eu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   37u,   37,  125,  100,   20, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED824Fu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   37u,   37,  125,  100,   20, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8250u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   37u,   37,  125,  100,   20, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8251u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   37u,   37,  125,  100,   20, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8252u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   37u,   37,  125,  100,   20, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED824Cu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   37u,   37,  125,  100,   20, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED824Du, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   37u,   37,  125,  100,   20, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED8247u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   37u,   37,  125,  100,   20, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    4,    5,  168,   20, 1u, 0x5DED8253u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    4,   35,  168,   20, 1u, 0x5DED8254u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_BTN_DES       ,   13u,   37,  125,  100,   20, 1u, 0x5DED8091u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    4,    5,  168,   20, 1u, 0x5DED8253u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    4,   35,  168,   20, 1u, 0x5DED8036u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_BTN_DES       ,   13u,   37,  125,  100,   20, 1u, 0x5DED8091u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    4,    5,  168,   20, 1u, 0x5DED8173u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    4,   35,  168,   20, 1u, 0x5DED824Au, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_EDITLABEL_DES ,   76u,    4,   65,  168,   20, 1u, 0x5DED824Au, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_EDITLABEL_DES ,   75u,    4,   95,  168,   20, 1u, 0x5DED824Au, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   13u,   37,  125,  100,   20, 1u, 0x5DED8091u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    4,    5,  168,   20, 1u, 0x5DED8255u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    4,   30,  168,   20, 1u, 0x5DED8256u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_BTN_DES       ,   13u,   37,  125,  100,   20, 1u, 0x5DED8091u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    4,    5,  168,   20, 1u, 0x5DED8253u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    4,   35,  168,   20, 1u, 0x5DED8175u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_BTN_DES       ,   13u,   37,  125,  100,   20, 1u, 0x5DED8091u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED81A4u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   37u,   37,  125,  100,   20, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED81A5u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   37u,   37,  125,  100,   20, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED81A8u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   37u,   37,  125,  100,   20, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED81A9u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_BTN_DES       ,   37u,   37,  125,  100,   20, 1u, 0x5DED8080u, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
};

static const PageDesc k_pages_part2[55] = {
    { 0x0411u,   0,   0, 176, 208, 0u, 2u,  24u,   0u,  5u },
    { 0x0412u,   0,   0, 176, 208, 0u, 2u,  20u,   5u,  4u },
    { 0x041Au,   0,   0, 176, 208, 0u, 1u,  36u,   9u,  8u },
    { 0x041Bu,   0,   0, 176, 208, 0u, 1u,  40u,  17u,  9u },
    { 0x041Cu,   0,   0, 176, 208, 0u, 1u,  36u,  26u,  8u },
    { 0x0425u,   0,   0, 176, 208, 0u, 1u,  44u,  34u, 10u },
    { 0x0424u,   0,   0, 176, 208, 0u, 2u,  12u,  44u,  2u },
    { 0x0426u,   0,   0, 176, 208, 0u, 2u,  12u,  46u,  2u },
    { 0x041Du,   0,   0, 176, 208, 0u, 1u,  32u,  48u,  7u },
    { 0x0420u,   0,   0, 176, 208, 0u, 1u,  40u,  55u,  9u },
    { 0x0422u,   0,   0, 176, 208, 0u, 1u,  48u,  64u, 11u },
    { 0x0423u,   0,   0, 176, 208, 0u, 1u,  48u,  75u, 11u },
    { 0x0421u,   0,   0, 176, 208, 0u, 2u,  12u,  86u,  2u },
    { 0x041Fu,   0,   0, 176, 208, 0u, 2u,  36u,  88u,  8u },
    { 0x041Eu,   0,   0, 176, 208, 0u, 2u,  36u,  96u,  8u },
    { 0x0448u,   0,   0, 176, 208, 0u, 2u,  20u, 104u,  4u },
    { 0x0413u,   0,   0, 176, 208, 0u, 2u,  28u, 108u,  5u },
    { 0x0446u,   0,   0, 176, 208, 0u, 2u,  20u, 113u,  4u },
    { 0x0447u,   0,   0, 176, 208, 0u, 2u,  20u, 117u,  4u },
    { 0x0414u,   0,   0, 176, 208, 0u, 1u,  80u, 121u, 19u },
    { 0x0415u,   0,   0, 176, 208, 0u, 1u,  52u, 140u, 12u },
    { 0x0416u,   0,   0, 176, 208, 0u, 1u,  52u, 152u, 12u },
    { 0x0417u,   0,   0, 176, 208, 0u, 1u,  52u, 164u, 12u },
    { 0x0418u,   0,   0, 176, 208, 0u, 1u,  52u, 176u, 12u },
    { 0x043Bu,   0,   0, 176, 208, 0u, 2u,  16u, 188u,  3u },
    { 0x043Cu,   0,   0, 176, 208, 0u, 2u,  16u, 191u,  3u },
    { 0x0427u,   0,   0, 176, 208, 0u, 2u,  16u, 194u,  3u },
    { 0x042Bu,   0,   0, 176, 208, 0u, 2u,  12u, 197u,  2u },
    { 0x0428u,   0,   0, 176, 208, 0u, 2u,  12u, 199u,  2u },
    { 0x0429u,   0,   0, 176, 208, 0u, 2u,  12u, 201u,  2u },
    { 0x042Au,   0,   0, 176, 208, 0u, 2u,  12u, 203u,  2u },
    { 0x042Cu,   0,   0, 176, 208, 0u, 2u,  12u, 205u,  2u },
    { 0x0449u,   0,   0, 176, 208, 0u, 2u,  12u, 207u,  2u },
    { 0x044Au,   0,   0, 176, 208, 0u, 2u,  12u, 209u,  2u },
    { 0x044Bu,   0,   0, 176, 208, 0u, 2u,  12u, 211u,  2u },
    { 0x044Cu,   0,   0, 176, 208, 0u, 2u,  12u, 213u,  2u },
    { 0x042Du,   0,   0, 176, 208, 0u, 2u,  16u, 215u,  3u },
    { 0x0430u,   0,   0, 176, 208, 0u, 2u,  12u, 218u,  2u },
    { 0x0431u,   0,   0, 176, 208, 0u, 2u,  12u, 220u,  2u },
    { 0x0432u,   0,   0, 176, 208, 0u, 2u,  12u, 222u,  2u },
    { 0x0433u,   0,   0, 176, 208, 0u, 2u,  12u, 224u,  2u },
    { 0x0434u,   0,   0, 176, 208, 0u, 2u,  12u, 226u,  2u },
    { 0x0435u,   0,   0, 176, 208, 0u, 2u,  12u, 228u,  2u },
    { 0x042Fu,   0,   0, 176, 208, 0u, 2u,  12u, 230u,  2u },
    { 0x042Eu,   0,   0, 176, 208, 0u, 2u,  12u, 232u,  2u },
    { 0x043Au,   0,   0, 176, 208, 0u, 2u,  12u, 234u,  2u },
    { 0x044Du,   0,   0, 176, 208, 0u, 2u,  16u, 236u,  3u },
    { 0x044Eu,   0,   0, 176, 208, 0u, 2u,  16u, 239u,  3u },
    { 0x043Du,   0,   0, 176, 208, 0u, 2u,  24u, 242u,  5u },
    { 0x044Fu,   0,   0, 176, 208, 0u, 2u,  16u, 247u,  3u },
    { 0x0450u,   0,   0, 176, 208, 0u, 2u,  16u, 250u,  3u },
    { 0x0436u,   0,   0, 176, 208, 0u, 2u,  12u, 253u,  2u },
    { 0x0437u,   0,   0, 176, 208, 0u, 2u,  12u, 255u,  2u },
    { 0x0438u,   0,   0, 176, 208, 0u, 2u,  12u, 257u,  2u },
    { 0x0439u,   0,   0, 176, 208, 0u, 2u,  12u, 259u,  2u },
};

/* ========================================================================= */
/*  Menu Layout Tables (Part 3: Help & Tutorial Menus, 11 pages)             */
/* ========================================================================= */
static const WidgetDesc k_widgets_part3[131] = {
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED809Fu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   35,  176,   20, 1u, 0x5DED80A0u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED80A1u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   65,  176,   20, 1u, 0x5DED80A2u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   80,  176,   20, 1u, 0x5DED80A3u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   95,  176,   20, 1u, 0x5DED80A4u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  110,  176,   20, 1u, 0x5DED80A5u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  125,  176,   20, 1u, 0x5DED80A6u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  140,  176,   20, 1u, 0x5DED80A7u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  155,  176,   20, 1u, 0x5DED80A8u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_HILITE_BTN    ,   47u,   14,  180,   60,   20, 1u, 0x5DED81FAu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_HILITE_BTN    ,   48u,  102,  180,   60,   20, 1u, 0x5DED81FBu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED80A9u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   35,  176,   20, 1u, 0x5DED80AAu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED80ABu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   65,  176,   20, 1u, 0x5DED80ACu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   80,  176,   20, 1u, 0x5DED80ADu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   95,  176,   20, 1u, 0x5DED80AEu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  110,  176,   20, 1u, 0x5DED80AFu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  125,  176,   20, 1u, 0x5DED80B0u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  140,  176,   20, 1u, 0x5DED80B1u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  155,  176,   20, 1u, 0x5DED80B2u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_HILITE_BTN    ,   47u,   14,  180,   60,   20, 1u, 0x5DED81FAu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_HILITE_BTN    ,   48u,  102,  180,   60,   20, 1u, 0x5DED81FBu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED80B3u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   35,  176,   20, 1u, 0x5DED80B4u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED80B5u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   65,  176,   20, 1u, 0x5DED80B6u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   80,  176,   20, 1u, 0x5DED80B7u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   95,  176,   20, 1u, 0x5DED80B8u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  110,  176,   20, 1u, 0x5DED80B9u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  125,  176,   20, 1u, 0x5DED80BAu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  140,  176,   20, 1u, 0x5DED80BBu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  155,  176,   20, 1u, 0x5DED80BCu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_HILITE_BTN    ,   47u,   14,  180,   60,   20, 1u, 0x5DED81FAu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_HILITE_BTN    ,   48u,  102,  180,   60,   20, 1u, 0x5DED81FBu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED80BDu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   35,  176,   20, 1u, 0x5DED80BEu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED80BFu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   65,  176,   20, 1u, 0x5DED80C0u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   80,  176,   20, 1u, 0x5DED80C1u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   95,  176,   20, 1u, 0x5DED80C2u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  110,  176,   20, 1u, 0x5DED80C3u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  125,  176,   20, 1u, 0x5DED80C4u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  140,  176,   20, 1u, 0x5DED80C5u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  155,  176,   20, 1u, 0x5DED80C6u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_HILITE_BTN    ,   47u,   14,  180,   60,   20, 1u, 0x5DED81FAu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_HILITE_BTN    ,   48u,  102,  180,   60,   20, 1u, 0x5DED81FBu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED80C7u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   35,  176,   20, 1u, 0x5DED80C8u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED80C9u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   65,  176,   20, 1u, 0x5DED80CAu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   80,  176,   20, 1u, 0x5DED80CBu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   95,  176,   20, 1u, 0x5DED80CCu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  110,  176,   20, 1u, 0x5DED80CDu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  125,  176,   20, 1u, 0x5DED80CEu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  140,  176,   20, 1u, 0x5DED80CFu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  155,  176,   20, 1u, 0x5DED80D0u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_HILITE_BTN    ,   47u,   14,  180,   60,   20, 1u, 0x5DED81FAu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_HILITE_BTN    ,   48u,  102,  180,   60,   20, 1u, 0x5DED81FBu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED80D1u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   35,  176,   20, 1u, 0x5DED80D2u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED80D3u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   65,  176,   20, 1u, 0x5DED80D4u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   80,  176,   20, 1u, 0x5DED80D5u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   95,  176,   20, 1u, 0x5DED80D6u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  110,  176,   20, 1u, 0x5DED80D7u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  125,  176,   20, 1u, 0x5DED80D8u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  140,  176,   20, 1u, 0x5DED80D9u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  155,  176,   20, 1u, 0x5DED80DAu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_HILITE_BTN    ,   47u,   14,  180,   60,   20, 1u, 0x5DED81FAu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_HILITE_BTN    ,   48u,  102,  180,   60,   20, 1u, 0x5DED81FBu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED814Bu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   35,  176,   20, 1u, 0x5DED80C8u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED80C9u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   65,  176,   20, 1u, 0x5DED80CAu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   80,  176,   20, 1u, 0x5DED80CBu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   95,  176,   20, 1u, 0x5DED80CCu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  110,  176,   20, 1u, 0x5DED80CDu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  125,  176,   20, 1u, 0x5DED80CEu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  140,  176,   20, 1u, 0x5DED80CFu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  155,  176,   20, 1u, 0x5DED80D0u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_BTN_DES       ,    7u,   58,  180,   60,   20, 1u, 0x5DED81FCu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED80DBu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   35,  176,   20, 1u, 0x5DED80DCu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED80DDu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   65,  176,   20, 1u, 0x5DED80DEu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   80,  176,   20, 1u, 0x5DED80DFu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   95,  176,   20, 1u, 0x5DED80E0u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  110,  176,   20, 1u, 0x5DED80E1u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  125,  176,   20, 1u, 0x5DED80E2u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  140,  176,   20, 1u, 0x5DED80E3u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  155,  176,   20, 1u, 0x5DED80E4u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_HILITE_BTN    ,   47u,   14,  180,   60,   20, 1u, 0x5DED81FAu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_HILITE_BTN    ,   48u,  102,  180,   60,   20, 1u, 0x5DED81FBu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED80E5u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   35,  176,   20, 1u, 0x5DED80E6u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED80E7u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   65,  176,   20, 1u, 0x5DED80E8u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   80,  176,   20, 1u, 0x5DED80E9u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   95,  176,   20, 1u, 0x5DED80EAu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  110,  176,   20, 1u, 0x5DED80EBu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  125,  176,   20, 1u, 0x5DED80ECu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  140,  176,   20, 1u, 0x5DED80EDu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  155,  176,   20, 1u, 0x5DED80EEu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_HILITE_BTN    ,   47u,   14,  180,   60,   20, 1u, 0x5DED81FAu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_HILITE_BTN    ,   48u,  102,  180,   60,   20, 1u, 0x5DED81FBu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED80EFu, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   35,  176,   20, 1u, 0x5DED80F0u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED80F1u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   65,  176,   20, 1u, 0x5DED80F2u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   80,  176,   20, 1u, 0x5DED80F3u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   95,  176,   20, 1u, 0x5DED80F4u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  110,  176,   20, 1u, 0x5DED80F5u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  125,  176,   20, 1u, 0x5DED80F6u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  140,  176,   20, 1u, 0x5DED80F7u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  155,  176,   20, 1u, 0x5DED80F8u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_HILITE_BTN    ,   47u,   14,  180,   60,   20, 1u, 0x5DED81FAu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_HILITE_BTN    ,   48u,  102,  180,   60,   20, 1u, 0x5DED81FBu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_LABEL         ,    0u,    0,    5,  176,   20, 1u, 0x5DED80F9u, 0x1000u, 0xFFFu, 0x1u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   35,  176,   20, 1u, 0x5DED80FAu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   50,  176,   20, 1u, 0x5DED80FBu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   65,  176,   20, 1u, 0x5DED80FCu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   80,  176,   20, 1u, 0x5DED80FDu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,   95,  176,   20, 1u, 0x5DED80FEu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  110,  176,   20, 1u, 0x5DED80FFu, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  125,  176,   20, 1u, 0x5DED8100u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  140,  176,   20, 1u, 0x5DED8101u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_LABEL         ,    0u,    0,  155,  176,   20, 1u, 0x5DED8102u, 0x1000u, 0xFFFu, 0x0u, 0x0u, 0u },
    { W_HILITE_BTN    ,   47u,   14,  180,   60,   20, 1u, 0x5DED81FAu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
    { W_HILITE_BTN    ,   48u,  102,  180,   60,   20, 1u, 0x5DED81FBu, 0x0u, 0x0u, 0x0u, 0x0u, 1u },
};

static const PageDesc k_pages_part3[11] = {
    { 0x03FBu,   0,   0, 176, 208, 0u, 1u,  52u,   0u, 12u },
    { 0x03FCu,   0,   0, 176, 208, 0u, 1u,  52u,  12u, 12u },
    { 0x03FDu,   0,   0, 176, 208, 0u, 1u,  52u,  24u, 12u },
    { 0x03FEu,   0,   0, 176, 208, 0u, 1u,  52u,  36u, 12u },
    { 0x03FFu,   0,   0, 176, 208, 0u, 1u,  52u,  48u, 12u },
    { 0x0400u,   0,   0, 176, 208, 0u, 1u,  52u,  60u, 12u },
    { 0x0405u,   0,   0, 176, 208, 0u, 1u,  52u,  72u, 11u },
    { 0x0401u,   0,   0, 176, 208, 0u, 1u,  52u,  83u, 12u },
    { 0x0402u,   0,   0, 176, 208, 0u, 1u,  52u,  95u, 12u },
    { 0x0403u,   0,   0, 176, 208, 0u, 1u,  52u, 107u, 12u },
    { 0x0404u,   0,   0, 176, 208, 0u, 1u,  52u, 119u, 12u },
};

/* ========================================================================= */
/*  0x10053460: CMenuSystem::createMenusL()                                  */
/* ========================================================================= */
bool decomp_menu_sys_create_menus_l(Cpu *cpu) {
    uint32_t self = cpu->r[0];

    uint32_t list = gcall1(cpu, IMP_CBASE_NEW_L, 0x0Cu);
    if (list != 0) list = gcall1(cpu, FN_LIST_CTOR, list);
    mem_w32(self + 0x24u, list);

    build_menu_pages(cpu, self, k_pages_part1, sizeof(k_pages_part1) / sizeof(k_pages_part1[0]), k_widgets_part1);

    cpu->r[0] = self;
    decomp_menu_sys_create_menus_part3(cpu);

    cpu->r[0] = self;
    decomp_menu_sys_create_menus_part2(cpu);

    menu_port_create_pages(cpu, self);
    return true;
}

/* ========================================================================= */
/*  0x1005A96C: CMenuSystem::createMenusPart2L()                             */
/* ========================================================================= */
bool decomp_menu_sys_create_menus_part2(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    build_menu_pages(cpu, self, k_pages_part2, sizeof(k_pages_part2) / sizeof(k_pages_part2[0]), k_widgets_part2);
    return true;
}

/* ========================================================================= */
/*  0x10062A40: CMenuSystem::createMenusPart3L()                             */
/* ========================================================================= */
bool decomp_menu_sys_create_menus_part3(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    build_menu_pages(cpu, self, k_pages_part3, sizeof(k_pages_part3) / sizeof(k_pages_part3[0]), k_widgets_part3);
    return true;
}
