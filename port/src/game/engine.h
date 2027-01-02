#ifndef SNAKES_DECOMP_ENGINE_H
#define SNAKES_DECOMP_ENGINE_H

#include "snakes_types.h"
#include "../runtime/cpu.h"

/* ================= Exact Guest VTable Addresses ================= */
#define VTABLE_CGAMEENGINE          0x1009B458u
#define VTABLE_CGAMEENGINE_IFACE04  0x1009B474u
#define VTABLE_CGAMEENGINE_IFACE08  0x1009B4C0u
#define VTABLE_CGAMEENGINE_IFACE0C  0x1009B4DCu
#define VTABLE_CGAMEENGINE_IFACE10  0x1009B498u
#define VTABLE_CGAMEENGINE_IFACE14  0x1009B4E8u
#define VTABLE_CGAMEENGINE_IFACE18  0x1009B464u
#define VTABLE_CGAMELOOPACTIVE      0x1009B1F0u

/* ================= Key CgameEngine Field Offsets ================= */
#define ENG_OFF_ACTIVE_FLAG         0x001Cu
#define ENG_OFF_SPLASH_FLAG         0x001Du
#define ENG_OFF_CUR_TUT_SPRITES     0x0020u
#define ENG_OFF_TUT_SPRITES_EN      0x0024u
#define ENG_OFF_TUT_SPRITES_ES      0x0028u
#define ENG_OFF_TUT_SPRITES_DE      0x002Cu
#define ENG_OFF_TUT_SPRITES_IT      0x0030u
#define ENG_OFF_TUT_SPRITES_FR      0x0034u
#define ENG_OFF_POWERUP_SPRITES     0x0038u
#define ENG_OFF_WINDOW_SPRITE       0x003Cu
#define ENG_OFF_FATNUMBERS          0x0040u
#define ENG_OFF_BIGFATNUMBERS       0x0044u
#define ENG_OFF_HEALTH_BAR          0x0048u
#define ENG_OFF_BOOST_BAR           0x004Cu
#define ENG_OFF_COUNTDOWN_TIMER     0x0050u
#define ENG_OFF_EVOLVER_EMPTY       0x0058u
#define ENG_OFF_EVOLVER_FULL        0x005Cu
#define ENG_OFF_LIFE_SPRITE         0x0064u
#define ENG_OFF_LIFE_SPRITE_COPY    0x0068u
#define ENG_OFF_MASTER_VOL          0x0070u
#define ENG_OFF_MUSIC_VOL           0x0074u
#define ENG_OFF_SFX_VOL             0x0078u
#define ENG_OFF_SFX_ON              0x007Cu
#define ENG_OFF_MUSIC_ON            0x007Du
#define ENG_OFF_MIXER               0x0298u
#define ENG_OFF_SFX_ARRAY           0x029Cu /* 21 CSample* (+0x29C..+0x2EC) */
#define ENG_OFF_LEVEL_GROOVES       0x02F0u
#define ENG_OFF_MENU_GROOVE         0x02F4u
#define ENG_OFF_GAME_END_GROOVE     0x02F8u
#define ENG_OFF_LEVEL_GROOVE_IDS    0x02FCu
#define ENG_OFF_NUM_LEVEL_GROOVES   0x0300u
#define ENG_OFF_GAME_LOOP_ACTIVE    0x0310u
#define ENG_OFF_FRAME_COUNTER       0x0324u
#define ENG_OFF_BT_COMM             0x0334u
#define ENG_OFF_MENU_MGR            0x1728u
#define ENG_OFF_FONT_SET            0x172Cu
#define ENG_OFF_RENDERER            0x1730u
#define ENG_OFF_MESH_MGR            0x1734u
#define ENG_OFF_STATE               0x1738u
#define ENG_OFF_PREV_STATE          0x173Cu
#define ENG_OFF_PLAY_SUBSTATE       0x1740u
#define ENG_OFF_PAUSE_STATE         0x1744u
#define ENG_OFF_IN_GAME_ACTIVE      0x1748u
#define ENG_OFF_NEED_REDRAW         0x1749u
#define ENG_OFF_ARENA               0x174Cu
#define ENG_OFF_GAME_MODE           0x17AEu
#define ENG_OFF_SNAKES              0x18F4u /* 4 CSnake* (+0x18F4..+0x1900) */
#define ENG_OFF_RFS                 0x1990u
#define ENG_OFF_LANG_ID             0x19A0u
#define ENG_OFF_ARENA_ONLINE        0x19B4u
#define ENG_OFF_RNG_SEED            0x1D00u
#define ENG_OFF_LEVEL_FLAGS         0x1DA4u /* int32_t[101] */
#define ENG_OFF_LEVEL_NAMES         0x1F34u /* uint16_t[101][128] (0x100 bytes each) */
#define ENG_OFF_VIEW                0x18AA0u

/* ================= Standalone Decompiled Audio API ================= */
void    engine_play_sfx(uint32_t eng_va, int32_t sfx_id, uint8_t loops);
void    engine_stop_sfx(uint32_t eng_va, int32_t sfx_id);
int32_t engine_is_sfx_playing(uint32_t eng_va, int32_t sfx_id);
void    engine_stop_looping_sfx(uint32_t eng_va);
void    engine_stop_all_audio(uint32_t eng_va);
void    engine_sync_master_volume(Cpu *cpu, uint32_t eng_va);
void    engine_apply_audio_settings(Cpu *cpu, uint32_t eng_va);
void    engine_play_level_groove(uint32_t eng_va, int32_t level_flag);
void    engine_play_mp_groove(uint32_t eng_va, int32_t mp_level);
void    engine_set_state(Cpu *cpu, uint32_t eng_va, int32_t new_state);

/* ================= ARM ABI Bridge Wrappers ================= */
/* Slice 10C-1: Engine Audio & CGameLoopActive (0x1000AAA4..0x1000B963 + 0x10094F5C) */
bool decomp_engine_set_mixer(Cpu *cpu);             /* 0x1000AAA4 */
bool decomp_engine_init_audio(Cpu *cpu);            /* 0x1000AAAC */
bool decomp_engine_load_groove_master(Cpu *cpu);    /* 0x1000ABD8 */
bool decomp_engine_load_sfx(Cpu *cpu);              /* 0x1000AE2C */
bool decomp_engine_free_audio(Cpu *cpu);            /* 0x1000B13C */
bool decomp_engine_restart_audio(Cpu *cpu);         /* 0x1000B248 */
bool decomp_engine_play_level_groove(Cpu *cpu);     /* 0x1000B2C4 */
bool decomp_engine_play_mp_groove(Cpu *cpu);        /* 0x1000B388 */
bool decomp_engine_apply_audio_settings(Cpu *cpu);  /* 0x1000B408 */
bool decomp_engine_is_audio_enabled(Cpu *cpu);      /* 0x1000B640 */
bool decomp_engine_sync_master_volume(Cpu *cpu);    /* 0x1000B678 */
bool decomp_engine_stop_all_audio(Cpu *cpu);        /* 0x1000B6AC */
bool decomp_engine_play_sfx_thunk(Cpu *cpu);        /* 0x10094F5C -> 0x1000B6E4 */
bool decomp_engine_stop_sfx(Cpu *cpu);              /* 0x1000B718 */
bool decomp_engine_is_sfx_playing(Cpu *cpu);        /* 0x1000B738 */
bool decomp_engine_stop_looping_sfx(Cpu *cpu);      /* 0x1000B764 */
bool decomp_gameloop_ctor(Cpu *cpu);                /* 0x1000B7A0 */
bool decomp_gameloop_new_lc(Cpu *cpu);              /* 0x1000B7D4 */
bool decomp_gameloop_new_l(Cpu *cpu);               /* 0x1000B818 */
bool decomp_gameloop_dtor(Cpu *cpu);                /* 0x1000B834 */
bool decomp_gameloop_construct_l(Cpu *cpu);         /* 0x1000B868 */
bool decomp_gameloop_run_l(Cpu *cpu);               /* 0x1000B86C */
bool decomp_gameloop_start(Cpu *cpu);               /* 0x1000B8C8 */
bool decomp_gameloop_do_cancel(Cpu *cpu);           /* 0x1000B8F8 */
bool decomp_engine_clear_mp_buffers(Cpu *cpu);      /* 0x1000B8FC */

/* Slice 10C-5: Bluetooth Multiplayer, Comms State Machine & Lockstep (0x1000B964..0x10010543 + 8 MI thunks) */
void engine_mp_reset_input_state(void);
void engine_mp_on_local_key(Cpu *cpu, uint32_t eng, uint32_t btn, uint32_t pressed);
bool decomp_engine_mp_kp_update(Cpu *cpu);                  /* 0x1000B964 */
bool decomp_engine_mp_send_tick(Cpu *cpu);                  /* 0x1000BB08 */
bool decomp_engine_bt_connections_existing_l(Cpu *cpu);     /* 0x1000BC68 */
bool decomp_engine_bt_get_name(Cpu *cpu);                   /* 0x1000BD7C */
bool decomp_engine_bt_prefix_and_set_name(Cpu *cpu);        /* 0x1000BE18 */
bool decomp_engine_bt_restore_saved_name(Cpu *cpu);         /* 0x1000BEC4 */
bool decomp_engine_bt_set_name(Cpu *cpu);                   /* 0x1000BEE8 */
bool decomp_engine_bt_is_power_on(Cpu *cpu);                /* 0x1000BF44 */
bool decomp_engine_bt_set_power(Cpu *cpu);                  /* 0x1000BFAC */
bool decomp_engine_bt_toggle_power(Cpu *cpu);               /* 0x1000BFF4 */
bool decomp_engine_bt_prepare_comms(Cpu *cpu);              /* 0x1000C020 */
bool decomp_engine_set_comms_state(Cpu *cpu);               /* 0x1000C108 */
bool decomp_engine_run_comms_sm(Cpu *cpu);                  /* 0x1000C124 */
bool decomp_engine_mp_send_endgame(Cpu *cpu);               /* 0x1000D4E0 */
bool decomp_engine_mp_has_pending_tick(Cpu *cpu);           /* 0x1000D620 */
bool decomp_engine_mp_step_tick(Cpu *cpu);                  /* 0x1000D644 */
bool decomp_engine_mp_trace_log(Cpu *cpu);                  /* 0x1000D840 */
bool decomp_engine_mp_xor_checksum(Cpu *cpu);               /* 0x1000D894 */
bool decomp_engine_mp_startup_comms_l(Cpu *cpu);            /* 0x1000D8C4 */
bool decomp_engine_mp_startup_comms(Cpu *cpu);              /* 0x1000D908 */
bool decomp_engine_mp_shutdown_comms(Cpu *cpu);             /* 0x1000D96C */
bool decomp_engine_mp_reset_lobby(Cpu *cpu);                /* 0x1000D9D4 */
bool decomp_engine_mp_open_host_lobby(Cpu *cpu);            /* 0x1000DA48 */
bool decomp_engine_mp_host_game(Cpu *cpu);                  /* 0x1000DA80 */
bool decomp_engine_mp_join_game(Cpu *cpu);                  /* 0x1000DCB4 */
bool decomp_engine_mp_connect_device(Cpu *cpu);             /* 0x1000DDB4 */
bool decomp_engine_mp_host_connect(Cpu *cpu);               /* 0x1000DE30 */
bool decomp_engine_mp_declare_players(Cpu *cpu);            /* 0x1000DE9C */
bool decomp_engine_mp_start_discovery(Cpu *cpu);            /* 0x1000E040 */
bool decomp_engine_mp_stop_discovery(Cpu *cpu);             /* 0x1000E1AC */
bool decomp_engine_mp_pause(Cpu *cpu);                      /* 0x1000E2A8 */
bool decomp_engine_mp_drop_client_slot(Cpu *cpu);           /* 0x1000E4C4 */
bool decomp_engine_mp_disconnect_all(Cpu *cpu);             /* 0x1000E544 */
bool decomp_engine_mp_fatal_error(Cpu *cpu);                /* 0x1000E650 */
bool decomp_engine_mp_fatal_error_str(Cpu *cpu);            /* 0x1000E6E0 */
bool decomp_engine_mp_timed_out(Cpu *cpu);                  /* 0x1000E6E4 */
bool decomp_engine_mp_end_game_host(Cpu *cpu);              /* 0x1000E718 */
bool decomp_engine_mp_reenter_lobby(Cpu *cpu);              /* 0x1000E7E0 */
bool decomp_engine_mp_request_endgame(Cpu *cpu);            /* 0x1000E7FC */
bool decomp_engine_mp_continue_game(Cpu *cpu);              /* 0x1000E820 */
bool decomp_engine_mp_send_parms(Cpu *cpu);                 /* 0x1000EA3C */
bool decomp_engine_mp_welcome_all(Cpu *cpu);                /* 0x1000EBA0 */
bool decomp_engine_mp_welcome_client(Cpu *cpu);             /* 0x1000EBCC */
bool decomp_engine_mp_start_game(Cpu *cpu);                 /* 0x1000ECDC */
bool decomp_engine_mp_apply_player_keys(Cpu *cpu);          /* 0x1000EE14 */
bool decomp_engine_mp_accept_player(Cpu *cpu);              /* 0x1000EEA0 */
bool decomp_engine_mp_kick_player(Cpu *cpu);                /* 0x1000EEF8 */
bool decomp_engine_mp_on_client_request(Cpu *cpu);          /* 0x1000EF1C */
bool decomp_engine_mp_on_declared(Cpu *cpu);                /* 0x1000F04C */
bool decomp_engine_mp_on_client_connected(Cpu *cpu);        /* 0x1000F3A4 */
bool decomp_engine_mp_on_disconnect(Cpu *cpu);              /* 0x1000F600 */
bool decomp_engine_mp_on_receive_data(Cpu *cpu);            /* 0x1000F7D8 */
bool decomp_engine_mp_found_device(Cpu *cpu);               /* 0x100101D0 */
bool decomp_engine_bt_free_searcher(Cpu *cpu);              /* 0x1001050C */
bool decomp_engine_mp_found_device_thunk(Cpu *cpu);         /* 0x10094C64 */
bool decomp_engine_mp_is_comms_active_thunk(Cpu *cpu);      /* 0x10094CFC */
bool decomp_engine_mp_run_comms_sm_thunk(Cpu *cpu);         /* 0x10094D04 */
bool decomp_engine_mp_on_client_request_thunk(Cpu *cpu);    /* 0x10095004 */
bool decomp_engine_mp_on_client_connected_thunk(Cpu *cpu);  /* 0x1009500C */
bool decomp_engine_mp_on_declared_thunk(Cpu *cpu);          /* 0x10095014 */
bool decomp_engine_mp_on_disconnect_thunk(Cpu *cpu);        /* 0x1009501C */
bool decomp_engine_mp_on_receive_data_thunk(Cpu *cpu);      /* 0x1009502C */

/* Slice 10C-2: Engine Construction, Resource Loading, Lifecycle & Input (0x10010544..0x10014187) */
bool decomp_engine_mp_start_connect(Cpu *cpu);      /* 0x10010544 */
bool decomp_engine_ctor(Cpu *cpu);                  /* 0x100105A4 */
bool decomp_engine_construct_l(Cpu *cpu);           /* 0x100109C0 */
bool decomp_engine_select_tut_lang(Cpu *cpu);       /* 0x10010C3C */
bool decomp_engine_init_loc(Cpu *cpu);              /* 0x10010C8C */
bool decomp_engine_load_fonts_menus(Cpu *cpu);      /* 0x10010D6C */
bool decomp_engine_load_splash_sprites(Cpu *cpu);   /* 0x10010F3C */
bool decomp_engine_load_game_sprites(Cpu *cpu);     /* 0x100112A0 */
bool decomp_engine_load_meshes_snakes(Cpu *cpu);    /* 0x100120E8 */
bool decomp_engine_init_arena_gameplay(Cpu *cpu);   /* 0x10012968 */
bool decomp_engine_copy_gamemgr_files(Cpu *cpu);    /* 0x10012AAC */
bool decomp_engine_bt_save_and_set(Cpu *cpu);       /* 0x10012C88 */
bool decomp_engine_bt_restore_name(Cpu *cpu);       /* 0x10012CF4 */
bool decomp_engine_load_level_defs(Cpu *cpu);       /* 0x10012D28 */
bool decomp_engine_start_game_session(Cpu *cpu);    /* 0x10013118 */
bool decomp_engine_init_renderer_bg(Cpu *cpu);      /* 0x10013298 */
bool decomp_engine_notify_view_ready(Cpu *cpu);     /* 0x100132D4 */
bool decomp_engine_reset_snakes_view(Cpu *cpu);     /* 0x100132E4 */
bool decomp_engine_stop_loop_comms(Cpu *cpu);       /* 0x10013340 */
bool decomp_engine_shutdown_session(Cpu *cpu);      /* 0x10013360 */
bool decomp_engine_dtor(Cpu *cpu);                  /* 0x1001343C */
bool decomp_engine_toggle_pause(Cpu *cpu);          /* 0x10013C38 */
bool decomp_engine_handle_key(Cpu *cpu);            /* 0x10013CF0 */
bool decomp_engine_resume_from_menu(Cpu *cpu);      /* 0x10014020 */
bool decomp_engine_set_state(Cpu *cpu);             /* 0x10014114 */

/* Slice 10C-4A: Camera, Gameplay Step, 3D Scene Draw & HUD Overlay (0x10014188..0x1001772F) */
bool decomp_engine_update_camera(Cpu *cpu);         /* 0x10014188 */
bool decomp_engine_reset_camera(Cpu *cpu);          /* 0x100157B4 */
bool decomp_engine_step_gameplay(Cpu *cpu);         /* 0x10015904 */
bool decomp_engine_update_arena_focus(Cpu *cpu);    /* 0x100161BC */
bool decomp_engine_draw_scene3d(Cpu *cpu);          /* 0x10016348 */
bool decomp_engine_update_hud_widgets(Cpu *cpu);    /* 0x10016508 */
bool decomp_engine_draw_hud_overlay(Cpu *cpu);      /* 0x10016704 */
void engine_free_synth_banners(Cpu *cpu);
bool decomp_engine_draw_floating_scores(Cpu *cpu);  /* 0x10016F70 */
bool decomp_engine_hide_popup_sprites(Cpu *cpu);    /* 0x100176FC */

/* Slice 10C-4B: Master Frame Renderer (0x10017730) */
bool decomp_engine_draw_frame(Cpu *cpu);            /* 0x10017730 */

/* Slice 10C-4C: Language Switch, Authority Check & Master Tick (0x1001C5EC..0x1001FAAB) */
bool decomp_engine_set_language(Cpu *cpu);          /* 0x1001C5EC */
bool decomp_engine_is_local_authority(Cpu *cpu);    /* 0x1001C674 */
bool decomp_engine_tick_frame(Cpu *cpu);            /* 0x1001C6F4 */

/* Slice 10C-3: High Scores, Key Bindings, Save/Load, Pause & HUD Banners (0x1001FAAC..0x10022344) */
bool decomp_engine_compute_mp_winner(Cpu *cpu);     /* 0x1001FAAC */
bool decomp_engine_check_highscore(Cpu *cpu);       /* 0x1001FC18 */
bool decomp_engine_insert_highscore(Cpu *cpu);      /* 0x1001FDE0 */
bool decomp_engine_reset_highscores(Cpu *cpu);      /* 0x1001FEB8 */
bool decomp_engine_set_menu_zorder(Cpu *cpu);       /* 0x1001FF18 */
bool decomp_engine_return_to_main_menu(Cpu *cpu);   /* 0x1001FF30 */
bool decomp_engine_clear_input_state(Cpu *cpu);     /* 0x1001FFF8 */
bool decomp_engine_scancode_to_idx(Cpu *cpu);       /* 0x10020088 */
bool decomp_engine_key_to_action(Cpu *cpu);         /* 0x10020468 */
bool decomp_engine_init_default_keys(Cpu *cpu);     /* 0x10020488 */
bool decomp_engine_rebind_key(Cpu *cpu);            /* 0x100205D0 */
bool decomp_engine_load_settings_trap(Cpu *cpu);    /* 0x10020660 */
bool decomp_engine_load_settings_l(Cpu *cpu);       /* 0x100206A0 */
bool decomp_engine_save_settings_l(Cpu *cpu);       /* 0x10020948 */
bool decomp_engine_delete_saved_game(Cpu *cpu);     /* 0x10020B80 */
bool decomp_engine_reset_all_data(Cpu *cpu);        /* 0x10020B94 */
bool decomp_engine_check_disk_space(Cpu *cpu);      /* 0x10020C34 */
bool decomp_engine_save_game_state(Cpu *cpu);       /* 0x10020CF8 */
bool decomp_engine_load_game_state(Cpu *cpu);       /* 0x10020E1C */
bool decomp_engine_has_saved_game(Cpu *cpu);        /* 0x10020F40 */
bool decomp_engine_serialize_game_state(Cpu *cpu);  /* 0x10020F9C */
bool decomp_engine_deserialize_game_state(Cpu *cpu);/* 0x10021144 */
bool decomp_engine_open_pause_menu(Cpu *cpu);       /* 0x100212A4 */
bool decomp_engine_request_pause(Cpu *cpu);         /* 0x1002145C */
bool decomp_engine_on_focus_lost(Cpu *cpu);         /* 0x100215A8 */
bool decomp_engine_draw_menu_bg(Cpu *cpu);          /* 0x10021680 */
bool decomp_engine_build_menu_bg(Cpu *cpu);         /* 0x1002198C */
bool decomp_engine_hud_banner_event(Cpu *cpu);      /* 0x10021BD4 */
bool decomp_engine_update_hud_banners(Cpu *cpu);    /* 0x10021D3C */

#endif /* SNAKES_DECOMP_ENGINE_H */
