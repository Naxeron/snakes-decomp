#ifndef SNAKES_DECOMP_VIEW_H
#define SNAKES_DECOMP_VIEW_H

#include "snakes_types.h"
#include "../runtime/cpu.h"

/* ================= Slice 11B-1: HUD Banners, System Monitors, CSnakesView & Timers ================= */
/* 0x10022348..0x10024BE7 (80 funcs + 9 MI thunks = 89 entries) */
bool decomp_engine_draw_hud_banners(Cpu *cpu);          /* 0x10022348 */
bool decomp_engine_abort_online_if_active(Cpu *cpu);    /* 0x10022D88 */
bool decomp_fps_avg_ctor(Cpu *cpu);                     /* 0x10022E14 */
bool decomp_fps_avg_dtor(Cpu *cpu);                     /* 0x10022E44 */
bool decomp_fps_avg_push(Cpu *cpu);                     /* 0x10022E70 */
bool decomp_fps_avg_get(Cpu *cpu);                      /* 0x10022EBC */
bool decomp_call_mon_ctor(Cpu *cpu);                    /* 0x10022EC4 */
bool decomp_call_mon_new_l(Cpu *cpu);                   /* 0x10022F0C */
bool decomp_call_mon_new_lc(Cpu *cpu);                  /* 0x10022F28 */
bool decomp_call_mon_construct_l(Cpu *cpu);             /* 0x10022F6C */
bool decomp_call_mon_dtor(Cpu *cpu);                    /* 0x10022F84 */
bool decomp_call_mon_start(Cpu *cpu);                   /* 0x10022FC0 */
bool decomp_call_mon_run_l(Cpu *cpu);                   /* 0x10023038 */
bool decomp_call_mon_do_cancel(Cpu *cpu);               /* 0x100230C4 */
bool decomp_charger_mon_ctor(Cpu *cpu);                 /* 0x100230CC */
bool decomp_charger_mon_new_l(Cpu *cpu);                /* 0x10023114 */
bool decomp_charger_mon_new_lc(Cpu *cpu);               /* 0x10023130 */
bool decomp_charger_mon_construct_l(Cpu *cpu);          /* 0x10023174 */
bool decomp_charger_mon_dtor(Cpu *cpu);                 /* 0x1002318C */
bool decomp_charger_mon_start(Cpu *cpu);                /* 0x100231C8 */
bool decomp_charger_mon_run_l(Cpu *cpu);                /* 0x10023240 */
bool decomp_charger_mon_do_cancel(Cpu *cpu);            /* 0x100232C4 */
bool decomp_keylock_mon_ctor(Cpu *cpu);                 /* 0x100232CC */
bool decomp_keylock_mon_new_l(Cpu *cpu);                /* 0x10023314 */
bool decomp_keylock_mon_new_lc(Cpu *cpu);               /* 0x10023330 */
bool decomp_keylock_mon_construct_l(Cpu *cpu);          /* 0x10023374 */
bool decomp_keylock_mon_dtor(Cpu *cpu);                 /* 0x1002338C */
bool decomp_keylock_mon_start(Cpu *cpu);                /* 0x100233C8 */
bool decomp_keylock_mon_run_l(Cpu *cpu);                /* 0x10023414 */
bool decomp_keylock_mon_do_cancel(Cpu *cpu);            /* 0x1002347C */
bool decomp_view_ctor(Cpu *cpu);                        /* 0x10023484 */
bool decomp_view_new_lc(Cpu *cpu);                      /* 0x10023580 */
bool decomp_view_new_l(Cpu *cpu);                       /* 0x100235D4 */
bool decomp_view_dtor(Cpu *cpu);                        /* 0x100235F0 */
bool decomp_view_build_app_path(Cpu *cpu);              /* 0x1002384C */
bool decomp_view_get_app_full_name(Cpu *cpu);           /* 0x100238E4 */
bool decomp_view_construct_l(Cpu *cpu);                 /* 0x10023930 */
bool decomp_view_clear_screen_black_l(Cpu *cpu);        /* 0x10023DC0 */
bool decomp_view_handle_msv_event_l(Cpu *cpu);          /* 0x10023E4C */
bool decomp_view_resume_dsa_l(Cpu *cpu);                /* 0x10023EDC */
bool decomp_view_cancel_all(Cpu *cpu);                  /* 0x10023F74 */
bool decomp_view_start_exit(Cpu *cpu);                  /* 0x10023FC8 */
bool decomp_view_trigger_step(Cpu *cpu);                /* 0x10024044 */
bool decomp_view_on_frame_timer(Cpu *cpu);              /* 0x10024080 */
bool decomp_view_do_cancel(Cpu *cpu);                   /* 0x100241C8 */
bool decomp_view_on_call_state(Cpu *cpu);               /* 0x100241CC */
bool decomp_view_on_charger_state(Cpu *cpu);            /* 0x10024214 */
bool decomp_view_pause_stop_dsa(Cpu *cpu);              /* 0x1002425C */
bool decomp_view_dsa_restart(Cpu *cpu);                 /* 0x100242E4 */
bool decomp_view_dsa_abort_now(Cpu *cpu);               /* 0x1002431C */
bool decomp_view_get_editor_ctx(Cpu *cpu);              /* 0x10024344 */
bool decomp_view_run_l(Cpu *cpu);                       /* 0x10024380 */
bool decomp_view_handle_key(Cpu *cpu);                  /* 0x100245DC */
bool decomp_view_handle_foreground_l(Cpu *cpu);         /* 0x100245F0 */
bool decomp_view_check_mmc_present(Cpu *cpu);           /* 0x10024648 */
bool decomp_frametimer_ctor(Cpu *cpu);                  /* 0x100246FC */
bool decomp_frametimer_dtor(Cpu *cpu);                  /* 0x10024730 */
bool decomp_frametimer_new_lc(Cpu *cpu);                /* 0x1002476C */
bool decomp_frametimer_new_l(Cpu *cpu);                 /* 0x100247B0 */
bool decomp_frametimer_construct_l(Cpu *cpu);           /* 0x100247CC */
bool decomp_frametimer_run_l(Cpu *cpu);                 /* 0x100247D0 */
bool decomp_frametimer_do_cancel(Cpu *cpu);             /* 0x10024830 */
bool decomp_backlight_ctor(Cpu *cpu);                   /* 0x10024834 */
bool decomp_backlight_get_elapsed(Cpu *cpu);            /* 0x10024898 */
bool decomp_backlight_dtor(Cpu *cpu);                   /* 0x100248A0 */
bool decomp_backlight_new_lc(Cpu *cpu);                 /* 0x100248DC */
bool decomp_backlight_new_l(Cpu *cpu);                  /* 0x10024918 */
bool decomp_backlight_construct_l(Cpu *cpu);            /* 0x10024934 */
bool decomp_backlight_start(Cpu *cpu);                  /* 0x10024938 */
bool decomp_backlight_do_cancel(Cpu *cpu);              /* 0x10024970 */
bool decomp_backlight_run_l(Cpu *cpu);                  /* 0x10024974 */
bool decomp_backlight_set_timeout(Cpu *cpu);            /* 0x10024A20 */
bool decomp_backlight_set_keep_on(Cpu *cpu);            /* 0x10024A44 */
bool decomp_blitter_ctor(Cpu *cpu);                     /* 0x10024A4C */
bool decomp_blitter_dtor(Cpu *cpu);                     /* 0x10024AA0 */
bool decomp_blitter_new_lc(Cpu *cpu);                   /* 0x10024AE0 */
bool decomp_blitter_new_l(Cpu *cpu);                    /* 0x10024B2C */
bool decomp_blitter_construct_l(Cpu *cpu);              /* 0x10024B48 */
bool decomp_blitter_request_wrap(Cpu *cpu);             /* 0x10024B4C */
bool decomp_blitter_request_render(Cpu *cpu);           /* 0x10024B50 */
bool decomp_blitter_run_l(Cpu *cpu);                    /* 0x10024B8C */
bool decomp_blitter_do_cancel(Cpu *cpu);                /* 0x10024BE0 */

/* MI Thunks for Slice 11B-1 */
bool decomp_view_is_mp_limited_thunk(Cpu *cpu);         /* 0x10094CF4 -> 0x10024164 */
bool decomp_view_on_frame_timer_thunk(Cpu *cpu);        /* 0x10094D0C -> 0x10024080 */
bool decomp_view_dsa_abort_thunk(Cpu *cpu);             /* 0x10094D14 -> 0x1002431C */
bool decomp_view_dsa_restart_thunk(Cpu *cpu);           /* 0x10094D2C -> 0x100242E4 */
bool decomp_view_msv_event_thunk(Cpu *cpu);             /* 0x10094D34 -> 0x10023E4C */
bool decomp_view_call_state_thunk(Cpu *cpu);            /* 0x10094D3C -> 0x100241CC */
bool decomp_view_charger_state_thunk(Cpu *cpu);         /* 0x10094D44 -> 0x10024214 */
bool decomp_view_keylock_state_thunk(Cpu *cpu);         /* 0x10094D4C -> 0x10024240 */
bool decomp_engine_reset_backlight_thunk(Cpu *cpu);     /* 0x10094F6C -> 0x10022D74 */

/* ================= Slice 11B-2A: Menu Button & Page-Enter Callbacks ================= */
/* 0x10024BE8, 0x10027A00 + 2 MI thunks (4 entries) */
bool decomp_engine_on_button_pressed(Cpu *cpu);         /* 0x10024BE8 */
bool decomp_engine_on_page_enter(Cpu *cpu);             /* 0x10027A00 */
bool decomp_engine_on_button_pressed_thunk(Cpu *cpu);   /* 0x10094F34 -> 0x10024BE8 */
bool decomp_engine_on_page_enter_thunk(Cpu *cpu);       /* 0x10094F44 -> 0x10027A00 */

/* ================= Slice 11B-2B: Menu Refresh, Update, Validators & OBEX ================= */
/* 0x10028AC4..0x1002C397 + 14 MI thunks (36 entries) */
bool decomp_engine_format_player_score(Cpu *cpu);       /* 0x10028AC4 */
bool decomp_engine_on_page_leave(Cpu *cpu);             /* 0x10028CC0 */
bool decomp_engine_on_refresh_page(Cpu *cpu);           /* 0x10028CC4 */
bool decomp_engine_on_page_update(Cpu *cpu);            /* 0x1002A830 */
bool decomp_engine_is_field_empty_or_default(Cpu *cpu); /* 0x1002BA24 */
bool decomp_engine_validate_arena_cred(Cpu *cpu);       /* 0x1002BA9C */
bool decomp_engine_validate_passwords_match(Cpu *cpu);  /* 0x1002BB74 */
bool decomp_engine_validate_dob_not_future(Cpu *cpu);   /* 0x1002BB98 */
bool decomp_engine_validate_dob_min_age(Cpu *cpu);      /* 0x1002BC30 */
bool decomp_engine_parse_dob_ddmmyyyy(Cpu *cpu);        /* 0x1002BC8C */
bool decomp_engine_validate_email(Cpu *cpu);            /* 0x1002BEC4 */
bool decomp_engine_obex_on_error(Cpu *cpu);             /* 0x1002BF30 */
bool decomp_engine_obex_on_progress(Cpu *cpu);          /* 0x1002BF6C */
bool decomp_engine_obex_noop(Cpu *cpu);                 /* 0x1002C034 */
bool decomp_engine_obex_on_disconnected(Cpu *cpu);      /* 0x1002C038 */
bool decomp_engine_obex_on_connected(Cpu *cpu);         /* 0x1002C084 */
bool decomp_engine_obex_on_send_error(Cpu *cpu);        /* 0x1002C0E8 */
bool decomp_engine_obex_on_sending(Cpu *cpu);           /* 0x1002C134 */
bool decomp_engine_obex_on_send_complete(Cpu *cpu);     /* 0x1002C198 */
bool decomp_engine_sis_log_msg(Cpu *cpu);               /* 0x1002C264 */
bool decomp_engine_sis_log_num(Cpu *cpu);               /* 0x1002C28C */
bool decomp_engine_sis_set_status(Cpu *cpu);            /* 0x1002C2E4 */

/* MI Thunks for Slice 11B-2B */
bool decomp_engine_obex_on_sending_thunk(Cpu *cpu);     /* 0x10094C74 */
bool decomp_engine_obex_on_send_complete_thunk(Cpu *cpu);/* 0x10094C7C */
bool decomp_engine_obex_on_disconnected_thunk(Cpu *cpu);/* 0x10094C84 */
bool decomp_engine_obex_noop_thunk(Cpu *cpu);           /* 0x10094C8C */
bool decomp_engine_obex_on_progress_thunk(Cpu *cpu);    /* 0x10094C94 */
bool decomp_engine_obex_on_send_error_thunk(Cpu *cpu);  /* 0x10094C9C */
bool decomp_engine_obex_on_connected_thunk(Cpu *cpu);   /* 0x10094CA4 */
bool decomp_engine_obex_on_error_thunk(Cpu *cpu);       /* 0x10094CAC */
bool decomp_engine_sis_log_msg_thunk(Cpu *cpu);         /* 0x10094CC4 */
bool decomp_engine_sis_set_status_thunk(Cpu *cpu);      /* 0x10094CCC */
bool decomp_engine_sis_log_num_thunk(Cpu *cpu);         /* 0x10094CD4 */
bool decomp_engine_on_page_leave_thunk(Cpu *cpu);       /* 0x10094F3C */
bool decomp_engine_on_refresh_page_thunk(Cpu *cpu);     /* 0x10094F4C */
bool decomp_engine_on_page_update_thunk(Cpu *cpu);      /* 0x10094F54 */

/* High-FPS MP client tick pacer hooks */
void view_mp_client_on_tick_queued(uint8_t slot);
void view_mp_client_pump(Cpu *cpu, uint64_t now_us);

#endif /* SNAKES_DECOMP_VIEW_H */
