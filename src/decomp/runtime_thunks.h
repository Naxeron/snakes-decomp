#ifndef SNAKES_DECOMP_RUNTIME_THUNKS_H
#define SNAKES_DECOMP_RUNTIME_THUNKS_H

#include <stdbool.h>
#include "../runtime/cpu.h"

/* Debug no-op matrix/vec print functions (0x1003B554..0x1003BE24) */
bool decomp_noop(Cpu *cpu);
bool decomp_ret_zero(Cpu *cpu);
bool decomp_ret_one(Cpu *cpu);

/* Cleanup / destructor / container / helper thunks (0x100948DC..0x100954F0) */
bool decomp_thunk_rreadstream_release(Cpu *cpu);     /* 0x100948DC */
bool decomp_thunk_rwritestream_close(Cpu *cpu);      /* 0x100948E0 */
bool decomp_thunk_cinstfile_close(Cpu *cpu);         /* 0x100948E4 */
bool decomp_thunk_rhandle_close(Cpu *cpu);           /* 0x100948E8 */
bool decomp_thunk_rfsbase_close(Cpu *cpu);           /* 0x100948EC */
bool decomp_thunk_get_field_08(Cpu *cpu);            /* 0x100948F0 */
bool decomp_thunk_ret_ro_1009a0a8(Cpu *cpu);         /* 0x10094900 */
bool decomp_thunk_copy_u32_ptr(Cpu *cpu);            /* 0x1009490C */
bool decomp_rptrarray_reset_destroy(Cpu *cpu);       /* 0x10094964, 0x100949C8 */
bool decomp_carrayptr_reset_destroy(Cpu *cpu);       /* 0x10094A2C */
bool decomp_thunk_dtor_10067cb0(Cpu *cpu);           /* 0x10094A84, 0x10094A88 */
bool decomp_thunk_dtor_1009b90c(Cpu *cpu);           /* 0x10094A8C */
bool decomp_thunk_dtor_1004c3b0(Cpu *cpu);           /* 0x10094AA4, 0x10094AA8, 0x10094ACC */
bool decomp_thunk_dtor_1009be3c(Cpu *cpu);           /* 0x10094AF0 */
bool decomp_thunk_ceikapp_dtor(Cpu *cpu);            /* 0x10094B00 */
bool decomp_thunk_cond_delete(Cpu *cpu);             /* 0x10094B78 */
bool decomp_thunk_carrayfix_dtor(Cpu *cpu);          /* 0x10094B84, 0x10094B88 */
bool decomp_thunk_init_5vec4(Cpu *cpu);              /* 0x10094B8C */

/* Multiple-inheritance this-adjustment thunks */
bool decomp_mi_m0c_10001354(Cpu *cpu);               /* 0x10094C6C */
bool decomp_mi_m14_10092afc(Cpu *cpu);               /* 0x10094CBC */
bool decomp_mi_m14_10092d3c(Cpu *cpu);               /* 0x10094CDC */
bool decomp_mi_m14_10092b0c(Cpu *cpu);               /* 0x10094CE4 */
bool decomp_mi_m18_10092bdc(Cpu *cpu);               /* 0x10094CEC */
bool decomp_mi_m1c_10092bcc(Cpu *cpu);               /* 0x10094D1C */
bool decomp_mi_m1c_10092bbc(Cpu *cpu);               /* 0x10094D24 */
bool decomp_mi_m04_1000a91c(Cpu *cpu);               /* 0x10094D54 */
bool decomp_mi_m04_1000a810(Cpu *cpu);               /* 0x10094D5C */
bool decomp_mi_m04_1009280c(Cpu *cpu);               /* 0x10094E14 */
bool decomp_mi_m04_100927fc(Cpu *cpu);               /* 0x10094E1C */
bool decomp_mi_m04_1000a6a4(Cpu *cpu);               /* 0x10094E24 */
bool decomp_mi_m04_1000460c(Cpu *cpu);               /* 0x10094ED4 */
bool decomp_mi_m04_100048a0(Cpu *cpu);               /* 0x10094F0C */
bool decomp_mi_m04_10004a20(Cpu *cpu);               /* 0x10094F2C */
bool decomp_mi_m04_10004d74(Cpu *cpu);               /* 0x10094F64 */
bool decomp_mi_m04_10004c70(Cpu *cpu);               /* 0x10094F84 */
bool decomp_mi_m34_1009419c(Cpu *cpu);               /* 0x10094F8C */
bool decomp_mi_m38_1009418c(Cpu *cpu);               /* 0x10094F94 */
bool decomp_mi_m3c_100940ec(Cpu *cpu);               /* 0x10094F9C */
bool decomp_mi_m40_1009412c(Cpu *cpu);               /* 0x10094FA4 */
bool decomp_mi_m40_1009410c(Cpu *cpu);               /* 0x10094FAC */
bool decomp_mi_m40_1009414c(Cpu *cpu);               /* 0x10094FB4 */
bool decomp_mi_m40_1009416c(Cpu *cpu);               /* 0x10094FBC */
bool decomp_mi_m40_1009413c(Cpu *cpu);               /* 0x10094FC4 */
bool decomp_mi_m40_1009411c(Cpu *cpu);               /* 0x10094FCC */
bool decomp_mi_m40_100940fc(Cpu *cpu);               /* 0x10094FD4 */
bool decomp_mi_m40_1009415c(Cpu *cpu);               /* 0x10094FDC */
bool decomp_mi_m40_1009417c(Cpu *cpu);               /* 0x10094FE4 */
bool decomp_mi_m48_10092d1c(Cpu *cpu);               /* 0x10094FEC */
bool decomp_mi_m4c_10092d2c(Cpu *cpu);               /* 0x10094FFC */
bool decomp_mi_m08_10069b40(Cpu *cpu);               /* 0x10095024 */
bool decomp_mi_m08_10002064(Cpu *cpu);               /* 0x10095034 */
bool decomp_mi_m08_10001e94(Cpu *cpu);               /* 0x1009503C */
bool decomp_mi_m08_1000171c(Cpu *cpu);               /* 0x10095044 */
bool decomp_mi_m08_10001a08(Cpu *cpu);               /* 0x1009504C */
bool decomp_mi_m08_10001a00(Cpu *cpu);               /* 0x10095054 */
bool decomp_mi_m08_10001900(Cpu *cpu);               /* 0x1009505C */
bool decomp_mi_m08_100018bc(Cpu *cpu);               /* 0x10095064 */
bool decomp_mi_m08_10001958(Cpu *cpu);               /* 0x1009506C */
bool decomp_mi_m08_100019ec(Cpu *cpu);               /* 0x10095074 */
bool decomp_mi_m08_10001a38(Cpu *cpu);               /* 0x1009507C */
bool decomp_mi_m08_10002b7c(Cpu *cpu);               /* 0x1009508C */
bool decomp_mi_m08_100020c8(Cpu *cpu);               /* 0x10095094 */
bool decomp_mi_m08_100015a4(Cpu *cpu);               /* 0x1009509C */
bool decomp_mi_m08_10001f24(Cpu *cpu);               /* 0x100950A4 */
bool decomp_mi_m08_is_active(Cpu *cpu);              /* 0x100950AC -> 0x10095308 */
bool decomp_mi_m08_10001fd0(Cpu *cpu);               /* 0x100950B4 */
bool decomp_mi_m08_set_profile(Cpu *cpu);            /* 0x100950BC -> 0x100954A4 */

/* Inline UI/Engine getters, setters, helpers (0x100950CC..0x100954F0) */
bool decomp_thunk_set_flag18_0(Cpu *cpu);            /* 0x100950F8, 0x10095190 */
bool decomp_thunk_set_flag18_1(Cpu *cpu);            /* 0x1009516C, 0x10095178, 0x10095184 */
bool decomp_thunk_add_24(Cpu *cpu);                  /* 0x10095208 */
bool decomp_thunk_get_f8(Cpu *cpu);                  /* 0x10095210 */
bool decomp_thunk_get_parent_scale(Cpu *cpu);        /* 0x10095218 */
bool decomp_thunk_get_134(Cpu *cpu);                 /* 0x1009523C */
bool decomp_thunk_get_130(Cpu *cpu);                 /* 0x10095244 */
bool decomp_thunk_get_14c(Cpu *cpu);                 /* 0x1009524C */
bool decomp_thunk_get_12c(Cpu *cpu);                 /* 0x1009525C */
bool decomp_thunk_hide_flag19(Cpu *cpu);             /* 0x1009526C, 0x10095278 */
bool decomp_thunk_show_flag19(Cpu *cpu);             /* 0x100954E4, 0x100954F0 */
bool decomp_thunk_edit_set_focused(Cpu *cpu);        /* 0x10095284 */
bool decomp_thunk_widget_set_focused(Cpu *cpu);      /* 0x100952B4, 0x100952D4 */
bool decomp_thunk_widget_clear_focused(Cpu *cpu);    /* 0x100952F4 */
bool decomp_thunk_get_u8_48(Cpu *cpu);               /* 0x10095300 */
bool decomp_thunk_ascii_label_draw(Cpu *cpu);        /* 0x1009531C */
bool decomp_thunk_reset_1c_struct(Cpu *cpu);         /* 0x1009539C */
bool decomp_thunk_zero_arena_profile(Cpu *cpu);      /* 0x100953D0 */
bool decomp_thunk_set_u8_48(Cpu *cpu);               /* 0x1009549C */
bool decomp_thunk_copy_bt_addr(Cpu *cpu);            /* 0x100954B0 */
bool decomp_thunk_set_134(Cpu *cpu);                 /* 0x100954C0 */
bool decomp_thunk_set_12c_clr_130(Cpu *cpu);         /* 0x100954CC */
bool decomp_thunk_set_u8_01(Cpu *cpu);               /* 0x100954DC */

#endif /* SNAKES_DECOMP_RUNTIME_THUNKS_H */
