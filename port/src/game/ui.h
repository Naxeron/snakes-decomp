#ifndef SNAKES_DECOMP_UI_H
#define SNAKES_DECOMP_UI_H

#include "snakes_types.h"
#include "../runtime/cpu.h"

/* Sub-pixel menu item vertex builder for high-FPS UI interpolation */
void menu_item_build_all_verts_fp(uint32_t item, int32_t y_fp, int32_t h_fp);

/* =========================================================================
 * Module 11C-1: Menu System, Base MenuItem, Dummy/Spacer & MenuPage
 * (0x1004FC5C..0x10052F73, 0x1005344C, 0x100664B8 + 5 MI thunks & 0x100954FC)
 * ========================================================================= */
bool decomp_menu_sys_ctor(Cpu *cpu);                   /* 0x1004FC5C */
bool decomp_menu_sys_dtor(Cpu *cpu);                   /* 0x1004FD80 */
bool decomp_menu_sys_update(Cpu *cpu);                 /* 0x1004FE38 */
bool decomp_menu_sys_focus_item_by_id(Cpu *cpu);       /* 0x1004FFB8 */
bool decomp_menu_sys_draw(Cpu *cpu);                   /* 0x10050058 */
bool decomp_menu_sys_push_page(Cpu *cpu);              /* 0x100500B8 */
bool decomp_menu_sys_find_page(Cpu *cpu);              /* 0x100501E8 */
bool decomp_menu_sys_pop_page(Cpu *cpu);               /* 0x1005021C */
bool decomp_menu_sys_refresh_page(Cpu *cpu);           /* 0x10050364 */
bool decomp_menu_sys_is_active(Cpu *cpu);              /* 0x10050390 */
bool decomp_menu_sys_clear_stack(Cpu *cpu);            /* 0x100503D0 */
bool decomp_menu_sys_pop_to_page(Cpu *cpu);            /* 0x10050498 */
bool decomp_menu_sys_is_page_on_stack(Cpu *cpu);       /* 0x1005057C */
bool decomp_menu_sys_is_top_page_in_range(Cpu *cpu);   /* 0x100505EC */
bool decomp_menu_sys_is_top_page(Cpu *cpu);            /* 0x10050638 */
bool decomp_menu_sys_unwind_to_page(Cpu *cpu);         /* 0x10050674 */
bool decomp_menu_sys_set_focused_widget(Cpu *cpu);     /* 0x10050734 */
bool decomp_menu_sys_set_renderer(Cpu *cpu);           /* 0x100507AC */
bool decomp_menu_sys_get_top_page(Cpu *cpu);           /* 0x100507B4 */
bool decomp_menu_sys_is_top_page_animating(Cpu *cpu);  /* 0x100507CC */
bool decomp_menu_sys_handle_key(Cpu *cpu);             /* 0x10050800 */
bool decomp_menu_sys_get_focused_editable_text(Cpu *cpu); /* 0x10052E28 */
bool decomp_menu_sys_on_edit_complete(Cpu *cpu);       /* 0x10052E68 */
bool decomp_menu_sys_add_page(Cpu *cpu);               /* 0x1005344C */
bool decomp_menu_sys_destroy_all_pages(Cpu *cpu);      /* 0x100664B8 */
bool decomp_menu_sys_get_page_ticks(Cpu *cpu);         /* 0x100954FC */
bool decomp_menu_sys_get_focused_rect_thunk(Cpu *cpu); /* 0x10094F14 */
bool decomp_menu_sys_get_focused_text_thunk(Cpu *cpu); /* 0x10094F1C */
bool decomp_menu_sys_get_focused_edit_thunk(Cpu *cpu); /* 0x10094F24 */
bool decomp_menu_sys_on_edit_complete_thunk(Cpu *cpu); /* 0x10094F74 */
bool decomp_menu_sys_get_page_ticks_thunk(Cpu *cpu);   /* 0x10094F7C */

bool decomp_menu_item_ctor(Cpu *cpu);                  /* 0x10050BB8 */
bool decomp_menu_item_default_ctor(Cpu *cpu);          /* 0x10050F08 */
bool decomp_menu_item_dtor(Cpu *cpu);                  /* 0x10050F98 */
bool decomp_menu_item_update(Cpu *cpu);                /* 0x10050FC8 */
bool decomp_menu_item_draw(Cpu *cpu);                  /* 0x100515A4 */
bool decomp_menu_item_translate(Cpu *cpu);             /* 0x10051D78 */
bool decomp_menu_item_resize(Cpu *cpu);                /* 0x10051DD8 */
bool decomp_menu_item_start_enter_anim(Cpu *cpu);      /* 0x10051E40 */
bool decomp_menu_item_snap_to_rest(Cpu *cpu);          /* 0x10052030 */
bool decomp_menu_item_start_exit_anim(Cpu *cpu);       /* 0x10052164 */
bool decomp_menu_item_set_pos(Cpu *cpu);               /* 0x10052218 */
bool decomp_menu_item_noop1(Cpu *cpu);                 /* 0x1005224C */
bool decomp_menu_item_noop2(Cpu *cpu);                 /* 0x10052250 */

bool decomp_menu_dummy_ctor1(Cpu *cpu);                /* 0x10052260 */
bool decomp_menu_dummy_ctor2(Cpu *cpu);                /* 0x100522A4 */
bool decomp_menu_dummy_dtor(Cpu *cpu);                 /* 0x100522E8 */
bool decomp_menu_spacer_ctor(Cpu *cpu);                /* 0x10052F3C */
bool decomp_menu_spacer_dtor(Cpu *cpu);                /* 0x10052F64 */

bool decomp_menu_page_ctor(Cpu *cpu);                  /* 0x100522F8 */
bool decomp_menu_page_dtor(Cpu *cpu);                  /* 0x10052490 */
bool decomp_menu_page_start_exit_anim(Cpu *cpu);       /* 0x10052528 */
bool decomp_menu_page_update(Cpu *cpu);                /* 0x10052584 */
bool decomp_menu_page_translate(Cpu *cpu);             /* 0x10052604 */
bool decomp_menu_page_draw(Cpu *cpu);                  /* 0x10052668 */
bool decomp_menu_page_set_pos(Cpu *cpu);               /* 0x100526D4 */
bool decomp_menu_page_start_slide_to(Cpu *cpu);        /* 0x10052700 */
bool decomp_menu_page_start_enter_all(Cpu *cpu);       /* 0x10052788 */
bool decomp_menu_page_snap_all(Cpu *cpu);              /* 0x100527D8 */
bool decomp_menu_page_reset_anim_all(Cpu *cpu);        /* 0x10052828 */
bool decomp_menu_page_find_item(Cpu *cpu);             /* 0x10052878 */
bool decomp_menu_page_get_first_selectable(Cpu *cpu);  /* 0x100528B8 */
bool decomp_menu_page_navigate(Cpu *cpu);              /* 0x10052928 */

/* =========================================================================
 * Module 11C-2: UI Widget Subclasses
 * (0x1004B770..0x1004FC5B, 0x10052F74..0x1005344B, 0x100664AC,
 *  0x10066554..0x10068163, 0x10094B04 = 71 entries)
 * ========================================================================= */
bool decomp_listbox_ctor(Cpu *cpu);                    /* 0x1004B770 */
bool decomp_listbox_dtor(Cpu *cpu);                    /* 0x1004B7EC */
bool decomp_listbox_clear(Cpu *cpu);                   /* 0x1004B83C */
bool decomp_listbox_clamp_scroll(Cpu *cpu);            /* 0x1004B8B4 */
bool decomp_listbox_handle_key(Cpu *cpu);              /* 0x1004B928 */
bool decomp_listbox_add_device(Cpu *cpu);              /* 0x1004BAF4 */
bool decomp_listbox_get_selected(Cpu *cpu);            /* 0x1004BC04 */
bool decomp_listbox_draw(Cpu *cpu);                    /* 0x1004BC0C */
bool decomp_listbox_update(Cpu *cpu);                  /* 0x1004C2D0 */

bool decomp_button_ctor_des(Cpu *cpu);                 /* 0x1004C2F0 */
bool decomp_button_ctor_wstr(Cpu *cpu);                /* 0x1004C350 */
bool decomp_button_dtor(Cpu *cpu);                     /* 0x1004C3B0 */
bool decomp_button_draw(Cpu *cpu);                     /* 0x1004C3C0 */
bool decomp_button_update(Cpu *cpu);                   /* 0x1004C49C */
bool decomp_button_translate(Cpu *cpu);                /* 0x1004C4AC */
bool decomp_button_resize(Cpu *cpu);                   /* 0x1004C4B0 */

bool decomp_hilite_btn_ctor(Cpu *cpu);                 /* 0x1004C4B4 */
bool decomp_hilite_btn_dtor(Cpu *cpu);                 /* 0x1004C4FC */
bool decomp_hilite_btn_draw(Cpu *cpu);                 /* 0x1004C50C */

bool decomp_toggle_dots_draw(Cpu *cpu);                /* 0x1004CCD4 */
bool decomp_toggle_onoff_draw(Cpu *cpu);               /* 0x1004D06C */

bool decomp_selector_draw(Cpu *cpu);                   /* 0x1004E090 */
bool decomp_selector_update(Cpu *cpu);                 /* 0x1004E598 */
bool decomp_selector_handle_key(Cpu *cpu);             /* 0x1004E614 */

bool decomp_sidetab_sel_ctor(Cpu *cpu);                /* 0x1004E6A4 */
bool decomp_sidetab_sel_draw(Cpu *cpu);                /* 0x1004E9C8 */
bool decomp_sidetab_sel_update(Cpu *cpu);              /* 0x1004EF28 */
bool decomp_sidetab_btn_ctor(Cpu *cpu);                /* 0x1004F18C */
bool decomp_sidetab_btn_draw(Cpu *cpu);                /* 0x1004F498 */
bool decomp_sidetab_btn_update(Cpu *cpu);              /* 0x1004F9F8 */

bool decomp_keybind_ctor(Cpu *cpu);                    /* 0x10052F74 */
bool decomp_keybind_dtor(Cpu *cpu);                    /* 0x10052FFC */
bool decomp_keybind_handle_key(Cpu *cpu);              /* 0x1005300C */
bool decomp_keybind_draw(Cpu *cpu);                    /* 0x100530AC */

bool decomp_ui_noop_664ac(Cpu *cpu);                   /* 0x100664AC */

bool decomp_slider_ctor(Cpu *cpu);                     /* 0x10066554 */
bool decomp_slider_dtor(Cpu *cpu);                     /* 0x100666C0 */
bool decomp_slider_translate(Cpu *cpu);                /* 0x100666D0 */
bool decomp_slider_noop(Cpu *cpu);                     /* 0x100666D4 */
bool decomp_slider_handle_key(Cpu *cpu);               /* 0x100666D8 */
bool decomp_slider_set_value(Cpu *cpu);                /* 0x10066738 */
bool decomp_slider_inc(Cpu *cpu);                      /* 0x1006678C */
bool decomp_slider_dec(Cpu *cpu);                      /* 0x100667BC */
bool decomp_slider_get_value(Cpu *cpu);                /* 0x100667EC */
bool decomp_slider_draw(Cpu *cpu);                     /* 0x100667F4 */

bool decomp_ui_progbar_ctor(Cpu *cpu);                 /* 0x10067278 */
bool decomp_ui_progbar_dtor(Cpu *cpu);                 /* 0x100675C4 */
bool decomp_ui_progbar_update(Cpu *cpu);               /* 0x100675F4 */
bool decomp_ui_progbar_get_ratio(Cpu *cpu);            /* 0x1006766C */
bool decomp_ui_progbar_set_value(Cpu *cpu);            /* 0x100676B0 */
bool decomp_ui_progbar_start_enter(Cpu *cpu);          /* 0x100676D8 */
bool decomp_ui_progbar_draw(Cpu *cpu);                 /* 0x100676F4 */

bool decomp_label_ctor1(Cpu *cpu);                     /* 0x100679A0 */
bool decomp_label_dtor(Cpu *cpu);                      /* 0x10067A24 */
bool decomp_label_ctor2(Cpu *cpu);                     /* 0x10067A34 */
bool decomp_label_draw(Cpu *cpu);                      /* 0x10067AB8 */
bool decomp_label_update(Cpu *cpu);                    /* 0x10067B7C */

bool decomp_editlabel_ctor_des(Cpu *cpu);              /* 0x10067B8C */
bool decomp_editlabel_ctor_wstr(Cpu *cpu);             /* 0x10067C24 */
bool decomp_editlabel_dtor(Cpu *cpu);                  /* 0x10067CB0 */
bool decomp_editlabel_set_mask(Cpu *cpu);              /* 0x10067D10 */
bool decomp_editlabel_refresh_mask(Cpu *cpu);          /* 0x10067D90 */
bool decomp_editlabel_set_des_nonempty(Cpu *cpu);      /* 0x10067E00 */
bool decomp_editlabel_set_des(Cpu *cpu);               /* 0x10067E48 */
bool decomp_editlabel_set_wstr(Cpu *cpu);              /* 0x10067E84 */

bool decomp_asciilabel_ctor(Cpu *cpu);                 /* 0x10067EF4 */
bool decomp_asciilabel_dtor(Cpu *cpu);                 /* 0x10067F98 */
bool decomp_asciilabel_set_str(Cpu *cpu);              /* 0x10067FE0 */
bool decomp_asciilabel_base_dtor(Cpu *cpu);            /* 0x10094B04 */
bool decomp_spritelabel_draw(Cpu *cpu);                /* 0x10068058 */

/* =========================================================================
 * Module 11C-3: Declarative Menu Builders (119 pages, 636 widgets)
 * ========================================================================= */
bool decomp_menu_sys_create_menus_l(Cpu *cpu);         /* 0x10053460 */
bool decomp_menu_sys_create_menus_part2(Cpu *cpu);     /* 0x1005A96C */
bool decomp_menu_sys_create_menus_part3(Cpu *cpu);     /* 0x10062A40 */

#endif /* SNAKES_DECOMP_UI_H */
