/*
 * Clean-room C decompilation of Snakes (6r45_1.app) CgameEngine Bluetooth
 * Multiplayer, GameComms State Machine, Discovery & Input Lockstep
 * (0x1000B964..0x10010543 + 8 MI thunks, 62 entries).
 */
#include "engine.h"
#include "view.h"
#include "../runtime/mem.h"
#include "../runtime/hle.h"
#include "../runtime/hooks.h"

#include <string.h>

extern void recomp_call(Cpu *cpu, uint32_t addr);

/* ================= Imported Symbian / GameComms Stub Addresses ================= */
#define IMP_GC2_CONNECTION_ROLE      0x1009238Cu
#define IMP_GC2_SEND_DATA            0x1009239Cu
#define IMP_GC2_SEND_DATA_TO         0x100923ACu
#define IMP_GC2_GET_LOCAL_DEV_NAME   0x100923BCu
#define IMP_GC2_SET_LOCAL_DEV_NAME   0x100923CCu
#define IMP_GC2_BT_POWER_STATE       0x100923DCu
#define IMP_GC2_SET_BT_POWER_STATE   0x100923ECu
#define IMP_GC2_DECLARE_REMOTE_DEV   0x100923FCu
#define IMP_GC2_CONNECT              0x1009240Cu
#define IMP_GC2_CONNECT_CLIENT       0x1009241Cu
#define IMP_GC2_DISCONNECT_CLIENT    0x1009242Cu
#define IMP_GCX_DISC_NEW_L           0x1009243Cu
#define IMP_GCX_DISC_START_L         0x1009244Cu
#define IMP_GC2_SET_HOST_ACCEPT      0x1009245Cu
#define IMP_GC2_NEW_L                0x1009246Cu
#define IMP_GC2_DISCONNECT           0x1009247Cu
#define IMP_GC2_START_HOST_L         0x1009248Cu
#define IMP_GC2_START_CLIENT_L       0x1009249Cu
#define IMP_GCX_DISC_CANCEL          0x100924ACu
#define IMP_GC2_CONNECT_STATE        0x100924BCu

#define IMP_TDESC8_PTR               0x10092D7Cu
#define IMP_MEM_COPY                 0x10092D8Cu
#define IMP_TBUFBASE8_CTOR           0x10092DFCu
#define IMP_TBUFBASE16_CTOR          0x10092E0Cu
#define IMP_MEM_FILLZ                0x10092E2Cu
#define IMP_RHANDLE_CLOSE            0x10092E7Cu
#define IMP_USER_TICK_COUNT          0x10092E8Cu
#define IMP_TDESC16_ATC              0x10092EECu
#define IMP_TDES16_COPY_DES          0x10092F0Cu
#define IMP_MEMSET                   0x10092F1Cu
#define IMP_MEMCPY                   0x10092F2Cu
#define IMP_TDES8_COPY_DES           0x10092F9Cu
#define IMP_TPTRC8_CTOR              0x100931CCu
#define IMP_TVERSION_CTOR            0x100931DCu
#define IMP_TBUFBASE16_CTOR_DES      0x100931ECu
#define IMP_TDES16_APPEND            0x100931FCu
#define IMP_TDESC16_LEFT             0x1009320Cu
#define IMP_TDES16_PTRZ              0x1009321Cu
#define IMP_TDES16_COPY_CSTR         0x1009322Cu
#define IMP_TDESC8_COMPARE           0x1009323Cu
#define IMP_TDESC8_ATC               0x1009324Cu
#define IMP_TDES16_DELETE            0x1009325Cu

#define IMP_RSOCKETSERV_CTOR         0x1009446Cu
#define IMP_RSOCKET_CTOR             0x1009448Cu
#define IMP_RSOCKETSERV_CONNECT      0x100944CCu
#define IMP_RSOCKET_OPEN             0x1009450Cu
#define IMP_RSOCKET_CLOSE            0x1009453Cu
#define IMP_RSOCKETSERV_FIND_PROTO   0x1009456Cu
#define IMP_RSOCKET_GET_OPT          0x1009457Cu

/* ================= Rodata Literals ================= */
#define LIT_6R45_PREFIX              0x10097080u /* TLitC16 "6R45" */
#define LIT_L2CAP_NAME               0x10097090u /* TLitC16 "L2CAP" */
#define RODATA_GAME_UID_PTR          0x1009A0F4u /* uint32_t 0x101FD3DB */
#define RODATA_DEFAULT_SLOTS         0x10099E74u /* 4x uint32_t: 0xF60, 0x9F, 0x1F0, 0xE0F */

/* ================= Guest Call & Trap Helpers ================= */

static uint32_t call_guest(Cpu *cpu, uint32_t target,
                           uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3) {
    uint32_t saved[5] = { cpu->r[0], cpu->r[1], cpu->r[2], cpu->r[3], cpu->r[14] };
    cpu->r[0] = r0;
    cpu->r[1] = r1;
    cpu->r[2] = r2;
    cpu->r[3] = r3;
    recomp_call(cpu, target);
    uint32_t ret = cpu->r[0];
    cpu->r[0] = saved[0];
    cpu->r[1] = saved[1];
    cpu->r[2] = saved[2];
    cpu->r[3] = saved[3];
    cpu->r[14] = saved[4];
    return ret;
}

static void call_guest_r01(Cpu *cpu, uint32_t target,
                           uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3,
                           uint32_t *out_r0, uint32_t *out_r1) {
    uint32_t saved[5] = { cpu->r[0], cpu->r[1], cpu->r[2], cpu->r[3], cpu->r[14] };
    cpu->r[0] = r0;
    cpu->r[1] = r1;
    cpu->r[2] = r2;
    cpu->r[3] = r3;
    recomp_call(cpu, target);
    *out_r0 = cpu->r[0];
    *out_r1 = cpu->r[1];
    cpu->r[0] = saved[0];
    cpu->r[1] = saved[1];
    cpu->r[2] = saved[2];
    cpu->r[3] = saved[3];
    cpu->r[14] = saved[4];
}

static uint32_t call_guest_5(Cpu *cpu, uint32_t target,
                             uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3,
                             uint32_t stk0) {
    uint32_t saved[6] = { cpu->r[0], cpu->r[1], cpu->r[2], cpu->r[3], cpu->r[13], cpu->r[14] };
    uint32_t sp = cpu->r[13] - 4u;
    mem_w32(sp, stk0);
    cpu->r[13] = sp;
    cpu->r[0] = r0;
    cpu->r[1] = r1;
    cpu->r[2] = r2;
    cpu->r[3] = r3;
    recomp_call(cpu, target);
    uint32_t ret = cpu->r[0];
    cpu->r[0] = saved[0];
    cpu->r[1] = saved[1];
    cpu->r[2] = saved[2];
    cpu->r[3] = saved[3];
    cpu->r[13] = saved[4];
    cpu->r[14] = saved[5];
    return ret;
}

static void call_vtable(Cpu *cpu, uint32_t obj_va, uint32_t slot_off,
                        uint32_t r1, uint32_t r2) {
    if (!obj_va) return;
    uint32_t vtbl = mem_r32(obj_va);
    uint32_t fn = mem_r32(vtbl + slot_off);
    call_guest(cpu, fn, obj_va, r1, r2, 0);
}

static inline void delete_virtual_obj(Cpu *cpu, uint32_t obj_va) {
    if (obj_va) call_vtable(cpu, obj_va, 8u, 3u, 0u);
}

static int32_t trap_call_mp(Cpu *cpu, uint32_t target,
                            uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3) {
    uint32_t saved_sp = cpu->r[13];
    uint32_t err_va = saved_sp - 4u;
    cpu->r[13] = err_va;
    TrapFrame *tf = hle_trap_push(cpu, err_va, err_va);
    if (setjmp(tf->env) == 0) {
        call_guest(cpu, target, r0, r1, r2, r3);
        hle_trap_pop(cpu);
        cpu->r[13] = saved_sp;
        return 0;
    } else {
        hle_trap_caught(cpu, tf);
        int32_t err = (int32_t)mem_r32(err_va);
        cpu->r[13] = saved_sp;
        return err;
    }
}

/* ================= Forward Declarations of Internal Helpers ================= */
static void     mp_trace_log(uint32_t eng, uint32_t code);
static void     mp_set_comms_state(Cpu *cpu, uint32_t eng, uint32_t state, uint32_t trigger_loop);
static void     mp_fatal_error(Cpu *cpu, uint32_t eng);
static uint32_t mp_startup_comms(Cpu *cpu, uint32_t eng);
static void     mp_reset_lobby(Cpu *cpu, uint32_t eng);
static uint32_t mp_bt_is_power_on(Cpu *cpu, uint32_t eng);
static void     mp_bt_set_power(Cpu *cpu, uint32_t eng, uint32_t enable);
static uint32_t mp_bt_set_name(Cpu *cpu, uint32_t eng, uint32_t name_des);
static void     mp_bt_restore_saved_name(Cpu *cpu, uint32_t eng);
static uint32_t mp_bt_prepare_comms(Cpu *cpu, uint32_t eng, uint32_t pending_action);
static void     mp_open_host_lobby(Cpu *cpu, uint32_t eng);
static void     mp_join_game(Cpu *cpu, uint32_t eng, uint32_t do_discover);
static void     mp_connect_device(Cpu *cpu, uint32_t eng, uint32_t dev_info_va);
static void     mp_start_discovery(Cpu *cpu, uint32_t eng, uint32_t filter_6r45);
static void     mp_stop_discovery(Cpu *cpu, uint32_t eng);
static void     mp_pause(Cpu *cpu, uint32_t eng, uint32_t broadcast);
static void     mp_drop_client_slot(Cpu *cpu, uint32_t eng, uint32_t slot);
static void     mp_disconnect_all(Cpu *cpu, uint32_t eng);
static void     mp_continue_game(Cpu *cpu, uint32_t eng);
static void     mp_send_parms(Cpu *cpu, uint32_t eng, uint32_t slot);
static void     mp_welcome_client(Cpu *cpu, uint32_t eng, uint32_t slot);
static void     mp_welcome_all(Cpu *cpu, uint32_t eng);
static void     mp_send_endgame(Cpu *cpu, uint32_t eng);
static void     mp_start_game(Cpu *cpu, uint32_t eng);
static void     mp_apply_player_keys(Cpu *cpu, uint32_t eng, uint32_t player_idx, uint32_t key_mask);

/* Convenience helper: push a menu page by ID via CMenuMgr */
static void mp_menu_push_page(Cpu *cpu, uint32_t eng, uint32_t page_id) {
    uint32_t menu = mem_r32(eng + ENG_OFF_MENU_MGR);
    uint32_t page = call_guest(cpu, 0x100501E8u, menu, page_id, 0, 0);
    call_guest(cpu, 0x100500B8u, menu, page, 1u, 0);
}

static void mp_menu_clear_and_push(Cpu *cpu, uint32_t eng, uint32_t page_id) {
    uint32_t menu = mem_r32(eng + ENG_OFF_MENU_MGR);
    call_guest(cpu, 0x100503D0u, menu, 0u, 0, 0);
    mp_menu_push_page(cpu, eng, page_id);
}

static uint32_t mp_send_8byte_pkt_to_clients(Cpu *cpu, uint32_t eng,
                                             const uint8_t pkt[8], uint32_t slot_filter_val,
                                             uint32_t log_ok, uint32_t log_err) {
    uint32_t saved_sp = cpu->r[13];
    uint32_t buf_va = saved_sp - 16u;
    uint32_t des_va = saved_sp - 24u;
    cpu->r[13] = des_va;
    for (uint32_t i = 0; i < 8u; i++) mem_w8(buf_va + i, pkt[i]);
    call_guest(cpu, IMP_TPTRC8_CTOR, des_va, buf_va, 8u, 0);

    uint32_t bt = mem_r32(eng + 0x33Cu);
    for (uint32_t i = 1u; i <= 3u; i++) {
        if (mem_r32(eng + 0x1840u + i * 4u) == slot_filter_val) {
            uint32_t cid = mem_r32(eng + 0x16BCu + i * 4u);
            if (cid != 0xFFu) {
                int32_t err = (int32_t)call_guest(cpu, IMP_GC2_SEND_DATA_TO, bt, cid, des_va, 0);
                mp_trace_log(eng, log_ok);
                if (err != 0) {
                    mp_trace_log(eng, log_err);
                    mp_fatal_error(cpu, eng);
                }
            }
        }
    }
    cpu->r[13] = saved_sp;
    return 0;
}

/* ============================================================================
 * 0x1000D840: Debug trace ring buffer (20 entries at eng+0x1750, cursor +0x17A0)
 * ============================================================================ */
static void mp_trace_log(uint32_t eng, uint32_t code) {
    int32_t idx = (int32_t)mem_r32(eng + 0x17A0u);
    mem_w32(eng + 0x1750u + (uint32_t)idx * 4u, code);
    idx++;
    mem_w32(eng + 0x17A0u, (uint32_t)idx);
    if (idx > 19) mem_w32(eng + 0x17A0u, 0u);
}

bool decomp_engine_mp_trace_log(Cpu *cpu) {
    mp_trace_log(cpu->r[0], cpu->r[1]);
    return true;
}

/* ============================================================================
 * 0x1000D894: 8-byte XOR checksum
 * ============================================================================ */
static uint32_t mp_xor_checksum(uint32_t ptr_va) {
    uint32_t w0 = mem_r32(ptr_va);
    uint32_t w1 = mem_r32(ptr_va + 4u);
    uint32_t acc = (w0 ^ (w0 >> 8) ^ (w0 >> 16)) & 0xFFu;
    acc ^= (w0 >> 24);
    acc ^= w1 ^ (w1 >> 8) ^ (w1 >> 16);
    acc &= 0xFFu;
    acc ^= (w1 >> 24);
    return acc;
}

bool decomp_engine_mp_xor_checksum(Cpu *cpu) {
    cpu->r[0] = mp_xor_checksum(cpu->r[1]);
    return true;
}

/* ============================================================================
 * MP Low-Latency Input, Tap-Latch & Local Turn Queue Sidecar
 * Emits 100% standard Symbian 8-bit keymasks over the existing wire protocol
 * (zero lockstep desync risk across peers).
 * ============================================================================ */
typedef struct MpLocalInput {
    uint8_t prev_mask;
    uint8_t client_latch_mask;
    uint8_t turn_q_bit[2];
    uint8_t turn_q_wide[2];
    int     turn_q_len;
    int     turn_inflight_ticks;
    int32_t turn_inflight_dir;
} MpLocalInput;

typedef struct MpHostInputBuf {
    uint8_t valid[4];
    uint8_t sent[4];
    uint8_t latest[4];
    uint8_t latched[4];
    uint8_t fell[4];
    uint8_t repress[4];
} MpHostInputBuf;

static MpLocalInput   s_mp_local;
static MpHostInputBuf s_mp_host_buf;

void engine_mp_reset_input_state(void) {
    memset(&s_mp_local, 0, sizeof(s_mp_local));
    memset(&s_mp_host_buf, 0, sizeof(s_mp_host_buf));
}

static void mp_send_client_keymask(Cpu *cpu, uint32_t eng, uint32_t bt, uint8_t mask) {
    uint32_t saved_sp = cpu->r[13];
    uint32_t pkt_va = saved_sp - 8u;
    uint32_t des_va = saved_sp - 16u;
    cpu->r[13] = des_va;
    for (uint32_t i = 0u; i < 8u; i++) mem_w8(pkt_va + i, 0u);
    mem_w8(pkt_va + 0u, 2u);
    mem_w8(pkt_va + 1u, mask);
    call_guest(cpu, IMP_TPTRC8_CTOR, des_va, pkt_va, 8u, 0);
    int32_t err = (int32_t)call_guest(cpu, IMP_GC2_SEND_DATA, bt, des_va, 0, 0);
    cpu->r[13] = saved_sp;
    if (err != 0) mp_fatal_error(cpu, eng);
}

static bool mp_local_snake_playable(uint32_t eng, uint32_t *out_snake_va) {
    if (mem_r8(eng + 0x1724u) != 0u) return false;
    uint32_t pid = mem_r32(eng + 0x17A4u);
    if (pid >= 4u) return false;
    uint32_t snake = mem_r32(eng + 0x18F4u + pid * 4u);
    if (!snake) return false;
    if (mem_r8(snake + 0xC6Du) != 0u) return false;
    if (mem_r8(snake + 0xC6Cu) != 0u) return false;
    if (mem_r8(snake + 0x1508u) != 0u) return false;
    if (out_snake_va) *out_snake_va = snake;
    return true;
}

void engine_mp_on_local_key(Cpu *cpu, uint32_t eng, uint32_t btn, uint32_t pressed) {
    if (btn > 7u) return;

    bool want_enh = !g_rt.use_virtual_time &&
                    (g_cfg.ctrl_tap_latch || g_cfg.ctrl_turn_queue || g_cfg.ctrl_low_latency);
    if (!want_enh) {
        if (pressed != 0u) mem_w8(eng + 0x1D48u + btn, 1u);
        else               mem_w8(eng + 0x1D51u + btn, 1u);
        mem_w8(eng + 0x1D5Au + btn, (uint8_t)pressed);
        return;
    }

    uint8_t prev_held = mem_r8(eng + 0x1D5Au + btn);
    bool rising_edge  = (pressed != 0u && prev_held == 0u);
    bool is_host      = (mem_r8(eng + 0x338u) != 0u);
    uint32_t snake    = 0u;
    bool playable     = mp_local_snake_playable(eng, &snake);

    /* 1. Optional 2-step turn queue for Left/Right (btn 0/1) matching singleplayer */
    if (g_cfg.ctrl_turn_queue && playable && (btn == 0u || btn == 1u) && rising_edge) {
        int32_t cur_dir  = (int32_t)mem_r32(snake + 0x08u);
        int32_t next_dir = (int32_t)mem_r32(snake + 0x10u);
        bool turn_busy = (next_dir != cur_dir) ||
                         (s_mp_local.turn_q_len > 0) ||
                         (s_mp_local.turn_inflight_ticks > 0 && cur_dir == s_mp_local.turn_inflight_dir);
        if (turn_busy) {
            uint8_t wide = (mem_r8(eng + 0x1D5Au + 4u) != 0u) ? 1u : 0u;
            if (s_mp_local.turn_q_len < 2) {
                s_mp_local.turn_q_bit[s_mp_local.turn_q_len]  = (uint8_t)btn;
                s_mp_local.turn_q_wide[s_mp_local.turn_q_len] = wide;
                s_mp_local.turn_q_len++;
            } else {
                s_mp_local.turn_q_bit[1]  = (uint8_t)btn;
                s_mp_local.turn_q_wide[1] = wide;
            }
            return;
        }
        s_mp_local.turn_inflight_ticks = is_host ? 2 : 4;
        s_mp_local.turn_inflight_dir   = cur_dir;
    }

    if (pressed != 0u) mem_w8(eng + 0x1D48u + btn, 1u);
    else               mem_w8(eng + 0x1D51u + btn, 1u);
    mem_w8(eng + 0x1D5Au + btn, (uint8_t)pressed);

    /* 2. Client immediate key transmission (eliminates up to 62.5 ms local send delay) */
    if (!is_host && playable && (g_cfg.ctrl_tap_latch || g_cfg.ctrl_low_latency)) {
        uint32_t bt = mem_r32(eng + 0x33Cu);
        if (!bt) return;
        if ((int32_t)call_guest(cpu, IMP_GC2_CONNECTION_ROLE, bt, 0, 0, 0) != 1) return;

        uint8_t bit = (uint8_t)(1u << btn);
        uint8_t cur_sent = s_mp_local.prev_mask;

        if (pressed != 0u) {
            if ((cur_sent & bit) == 0u) {
                uint8_t new_mask = (uint8_t)(cur_sent | bit);
                mem_w8(eng + 0x1D48u + btn, 0u);
                s_mp_local.prev_mask = new_mask;
                s_mp_local.client_latch_mask |= bit;
                mp_send_client_keymask(cpu, eng, bt, new_mask);
            }
        } else {
            if ((cur_sent & bit) != 0u && (s_mp_local.client_latch_mask & bit) == 0u) {
                uint8_t new_mask = (uint8_t)(cur_sent & (uint8_t)(~bit));
                mem_w8(eng + 0x1D51u + btn, 0u);
                s_mp_local.prev_mask = new_mask;
                mp_send_client_keymask(cpu, eng, bt, new_mask);
            }
        }
    }
}

/* ============================================================================
 * 0x1000B964: mpKP_update — pack local key edges & send/buffer player input mask
 * ============================================================================ */
static void mp_kp_update(Cpu *cpu, uint32_t eng) {
    uint32_t bt = mem_r32(eng + 0x33Cu);
    if (!bt) return;

    int32_t role = (int32_t)call_guest(cpu, IMP_GC2_CONNECTION_ROLE, bt, 0, 0, 0);
    bool want_enh = !g_rt.use_virtual_time &&
                    (g_cfg.ctrl_tap_latch || g_cfg.ctrl_turn_queue || g_cfg.ctrl_low_latency);

    if (!want_enh) {
        uint32_t mask = 0u;
        uint32_t changed = 0u;
        for (uint32_t i = 0u; i <= 7u; i++) {
            if (mem_r8(eng + 0x1D51u + i) != 0u || mem_r8(eng + 0x1D48u + i) != 0u) {
                mem_w8(eng + 0x1D51u + i, 0u);
                mem_w8(eng + 0x1D48u + i, 0u);
                changed = 1u;
            }
            if (mem_r8(eng + 0x1D5Au + i) != 0u) {
                mask = (mask | (1u << i)) & 0xFFu;
            }
        }

        if (role == 1) {
            if (!mp_local_snake_playable(eng, NULL)) return;
            if (!changed) return;
            mp_send_client_keymask(cpu, eng, bt, (uint8_t)mask);
        } else if (role == 2) {
            uint32_t buf_idx = mem_r32(eng + 0x171Cu);
            mem_w8(eng + 0x170Du + (buf_idx << 3), (uint8_t)mask);
        }
        return;
    }

    uint32_t snake = 0u;
    bool playable = mp_local_snake_playable(eng, &snake);
    if (!playable) {
        s_mp_local.turn_q_len          = 0;
        s_mp_local.turn_inflight_ticks = 0;
        if (role == 1) {
            for (uint32_t i = 0u; i <= 7u; i++) {
                mem_w8(eng + 0x1D51u + i, 0u);
                mem_w8(eng + 0x1D48u + i, 0u);
            }
            s_mp_local.client_latch_mask = 0u;
            return;
        }
    }

    /* Advance in-flight turn tracker & pop queued turn as soon as corner completes */
    uint8_t injected_mask = 0u;
    if (playable && g_cfg.ctrl_turn_queue) {
        int32_t cur_dir  = (int32_t)mem_r32(snake + 0x08u);
        int32_t next_dir = (int32_t)mem_r32(snake + 0x10u);
        if (next_dir != cur_dir || cur_dir != s_mp_local.turn_inflight_dir) {
            s_mp_local.turn_inflight_ticks = 0;
        } else if (s_mp_local.turn_inflight_ticks > 0) {
            s_mp_local.turn_inflight_ticks--;
        }

        bool manual_turn_pending = (mem_r8(eng + 0x1D48u + 0u) != 0u) ||
                                   (mem_r8(eng + 0x1D48u + 1u) != 0u);
        if (s_mp_local.turn_q_len > 0 && next_dir == cur_dir &&
            s_mp_local.turn_inflight_ticks == 0 && !manual_turn_pending) {
            uint8_t qbit  = s_mp_local.turn_q_bit[0];
            uint8_t qwide = s_mp_local.turn_q_wide[0];
            uint8_t qmask = (uint8_t)(1u << qbit);
            if ((s_mp_local.prev_mask & qmask) != 0u) {
                /* Force falling edge this tick so next tick emits a clean 0->1 turn */
                mem_w8(eng + 0x1D5Au + qbit, 0u);
                mem_w8(eng + 0x1D51u + qbit, 1u);
            } else {
                s_mp_local.turn_q_bit[0]  = s_mp_local.turn_q_bit[1];
                s_mp_local.turn_q_wide[0] = s_mp_local.turn_q_wide[1];
                s_mp_local.turn_q_len--;
                mem_w8(eng + 0x1D48u + qbit, 1u);
                injected_mask |= qmask;
                if (qwide) {
                    mem_w8(eng + 0x1D48u + 4u, 1u);
                    injected_mask |= (uint8_t)(1u << 4);
                }
                s_mp_local.turn_inflight_ticks = (role == 2) ? 2 : 4;
                s_mp_local.turn_inflight_dir   = cur_dir;
            }
        }
    }

    uint8_t prev = s_mp_local.prev_mask;
    uint8_t mask = 0u;
    for (uint32_t i = 0u; i <= 7u; i++) {
        uint8_t bit           = (uint8_t)(1u << i);
        bool    held          = (mem_r8(eng + 0x1D5Au + i) != 0u);
        bool    pressed_edge  = (mem_r8(eng + 0x1D48u + i) != 0u);
        bool    released_edge = (mem_r8(eng + 0x1D51u + i) != 0u);
        bool    was_down      = ((prev & bit) != 0u);

        mem_w8(eng + 0x1D48u + i, 0u);
        mem_w8(eng + 0x1D51u + i, 0u);

        if (g_cfg.ctrl_tap_latch || (injected_mask & bit) != 0u) {
            if (was_down) {
                if (released_edge && pressed_edge) {
                    /* Release + re-press within 1 tick: emit 0 now, 1 next tick */
                    mem_w8(eng + 0x1D48u + i, 1u);
                } else if (held) {
                    mask |= bit;
                }
            } else {
                if (held || pressed_edge) {
                    mask |= bit;
                    if (!held) {
                        /* Quick tap already released: schedule falling edge next tick */
                        mem_w8(eng + 0x1D51u + i, 1u);
                    }
                }
            }
        } else {
            if (held) mask |= bit;
        }
    }

    if (role == 1) {
        s_mp_local.client_latch_mask = (uint8_t)(mask & (uint8_t)(~prev));
        if (mask != prev) {
            s_mp_local.prev_mask = mask;
            mp_send_client_keymask(cpu, eng, bt, mask);
        }
    } else if (role == 2) {
        s_mp_local.prev_mask = mask;
        uint32_t buf_idx = mem_r32(eng + 0x171Cu);
        mem_w8(eng + 0x170Du + (buf_idx << 3), mask);
    }
}

bool decomp_engine_mp_kp_update(Cpu *cpu) {
    mp_kp_update(cpu, cpu->r[0]);
    return true;
}

/* ============================================================================
 * 0x1000BB08: mp_sendTick — swap double-buffered input & broadcast tick packet
 * ============================================================================ */
static void mp_send_tick(Cpu *cpu, uint32_t eng) {
    uint32_t bt = mem_r32(eng + 0x33Cu);
    if (!bt) return;
    if ((int32_t)call_guest(cpu, IMP_GC2_CONNECTION_ROLE, bt, 0, 0, 0) != 2) return;

    uint32_t cur = mem_r32(eng + 0x171Cu);
    uint32_t next = (cur + 1u) & 1u;
    for (uint32_t i = 0u; i < 8u; i++) {
        mem_w8(eng + 0x170Cu + (next << 3) + i, mem_r8(eng + 0x170Cu + (cur << 3) + i));
    }
    if (!g_rt.use_virtual_time) {
        for (uint32_t slot = 1u; slot <= 3u; slot++) {
            if (!s_mp_host_buf.valid[slot]) continue;
            uint8_t bcast   = mem_r8(eng + 0x170Du + slot + (cur << 3));
            uint8_t next_km = (uint8_t)(s_mp_host_buf.latest[slot] | s_mp_host_buf.repress[slot]);
            mem_w8(eng + 0x170Du + slot + (next << 3), next_km);
            s_mp_host_buf.sent[slot]    = bcast;
            s_mp_host_buf.latched[slot] = s_mp_host_buf.repress[slot];
            s_mp_host_buf.fell[slot]    = 0u;
            s_mp_host_buf.repress[slot] = 0u;
        }
    }
    mem_w32(eng + 0x1720u, cur);
    mem_w32(eng + 0x171Cu, next);

    uint32_t saved_sp = cpu->r[13];
    uint32_t pkt_va = saved_sp - 12u;
    uint32_t des_va = saved_sp - 20u;
    cpu->r[13] = des_va;

    uint32_t prev = mem_r32(eng + 0x1720u);
    uint32_t pbase = eng + (prev << 3);
    mem_w8(pkt_va + 0u, 7u);
    mem_w8(pkt_va + 1u, mem_r8(eng + 0x1819Cu));
    mem_w8(pkt_va + 2u, mem_r8(pbase + 0x170Du));
    mem_w8(pkt_va + 3u, mem_r8(pbase + 0x170Eu));
    mem_w8(pkt_va + 4u, mem_r8(pbase + 0x170Fu));
    mem_w8(pkt_va + 5u, mem_r8(pbase + 0x1710u));
    uint32_t timer_val = mem_r32(eng + 0x18B90u);
    mem_w8(pkt_va + 6u, (uint8_t)(timer_val & 0xFFu));
    mem_w8(pkt_va + 7u, (uint8_t)((timer_val >> 8) & 0xFFu));
    mem_w8(pkt_va + 8u, (uint8_t)((timer_val >> 16) & 0xFFu));
    mem_w8(pkt_va + 9u, (uint8_t)((timer_val >> 24) & 0xFFu));

    call_guest(cpu, IMP_TPTRC8_CTOR, des_va, pkt_va, 10u, 0);
    for (uint32_t i = 1u; i <= 3u; i++) {
        uint32_t cid = mem_r32(eng + 0x16BCu + i * 4u);
        if (cid != 0xFFu) {
            int32_t err = (int32_t)call_guest(cpu, IMP_GC2_SEND_DATA_TO,
                                              mem_r32(eng + 0x33Cu), cid, des_va, 0);
            if (err != 0) mp_fatal_error(cpu, eng);
        }
    }
    cpu->r[13] = saved_sp;
}

bool decomp_engine_mp_send_tick(Cpu *cpu) {
    mp_send_tick(cpu, cpu->r[0]);
    return true;
}

/* ============================================================================
 * 0x1000BC68: BTConnectionsAreExistingL — check L2CAP active connection count
 * ============================================================================ */
static uint32_t mp_bt_connections_existing_l(Cpu *cpu, uint32_t eng) {
    uint32_t saved_sp = cpu->r[13];
    uint32_t frame = saved_sp - 0xF8u;
    cpu->r[13] = frame;

    uint32_t sock_serv = frame + 0x04u;
    uint32_t proto_name = frame + 0x08u;
    uint32_t proto_desc = frame + 0x50u;
    uint32_t pckg_buf = frame + 0xBCu;
    uint32_t sock = frame + 0xC8u;

    call_guest(cpu, IMP_RSOCKETSERV_CTOR, sock_serv, 0, 0, 0);
    call_guest(cpu, IMP_RSOCKET_CTOR, sock, 0, 0, 0);
    call_guest(cpu, IMP_TBUFBASE8_CTOR, pckg_buf, 4u, 4u, 0);

    uint32_t result = 0u;
    int32_t err = (int32_t)call_guest(cpu, IMP_RSOCKETSERV_CONNECT, sock_serv, 8u, 0, 0);
    if (err == 0) {
        call_guest(cpu, IMP_TBUFBASE16_CTOR, proto_desc, 0x20u, 0, 0);
        call_guest(cpu, IMP_TVERSION_CTOR, frame + 0xA4u, 0, 0, 0);
        call_guest(cpu, IMP_TBUFBASE16_CTOR_DES, proto_name, LIT_L2CAP_NAME, 0x20u, 0);
        err = (int32_t)call_guest(cpu, IMP_RSOCKETSERV_FIND_PROTO, sock_serv, proto_name, proto_desc, 0);
        if (err == 0) {
            uint32_t addr_fam = mem_r32(frame + 0x98u);
            uint32_t sock_type = mem_r32(frame + 0x9Cu);
            uint32_t protocol = mem_r32(frame + 0xA0u);
            err = (int32_t)call_guest_5(cpu, IMP_RSOCKET_OPEN,
                                        sock, sock_serv, addr_fam, sock_type, protocol);
            if (err == 0) {
                err = (int32_t)call_guest(cpu, IMP_RSOCKET_GET_OPT, sock, 0u, 0x1011u, pckg_buf);
                if (err == 0) {
                    result = (mem_r32(frame + 0xC4u) != 0u) ? 1u : 0u;
                }
                call_guest(cpu, IMP_RSOCKET_CLOSE, sock, 0, 0, 0);
            }
        }
        call_guest(cpu, IMP_RHANDLE_CLOSE, sock_serv, 0, 0, 0);
    }

    if (err != 0) mp_fatal_error(cpu, eng);
    cpu->r[13] = saved_sp;
    return result;
}

bool decomp_engine_bt_connections_existing_l(Cpu *cpu) {
    cpu->r[0] = mp_bt_connections_existing_l(cpu, cpu->r[0]);
    return true;
}

/* ============================================================================
 * 0x1000BD7C: BTGetName
 * ============================================================================ */
static uint32_t mp_bt_get_name(Cpu *cpu, uint32_t eng, uint32_t out_des) {
    if (mem_r32(eng + 0x33Cu) == 0u) {
        if ((mp_startup_comms(cpu, eng) & 0xFFu) == 0u) return 0u;
    }
    int32_t err = (int32_t)call_guest(cpu, IMP_GC2_GET_LOCAL_DEV_NAME,
                                      mem_r32(eng + 0x33Cu), out_des, 0, 0);
    if (err == 0) return 1u;
    mp_fatal_error(cpu, eng);
    return 0u;
}

bool decomp_engine_bt_get_name(Cpu *cpu) {
    cpu->r[0] = mp_bt_get_name(cpu, cpu->r[0], cpu->r[1]);
    return true;
}

/* ============================================================================
 * 0x1000BE18: Save BT name if needed, prefix "6R45", truncate to 30 chars, set BT name
 * ============================================================================ */
static void mp_bt_prefix_and_set_name(Cpu *cpu, uint32_t eng) {
    if (mem_r8(eng + 0x9C1u) == 0u) {
        uint8_t ok = (uint8_t)mp_bt_get_name(cpu, eng, eng + 0x9C4u);
        mem_w8(eng + 0x9C1u, ok);
    }
    uint32_t saved_name = eng + 0x9C4u;
    call_guest(cpu, IMP_TDES16_COPY_DES, eng + 0x380u, saved_name, 0, 0);

    uint32_t prefixed = eng + 0xBD0u;
    call_guest(cpu, IMP_TDES16_COPY_DES, prefixed, LIT_6R45_PREFIX, 0, 0);
    call_guest(cpu, IMP_TDES16_APPEND, prefixed, saved_name, 0, 0);

    int32_t len = (int32_t)(mem_r32(prefixed) & 0x0FFFFFFFu);
    if (len > 29) {
        uint32_t saved_sp = cpu->r[13];
        uint32_t ptrc_va = saved_sp - 8u;
        cpu->r[13] = ptrc_va;
        uint32_t lo = 0, hi = 0;
        call_guest_r01(cpu, IMP_TDESC16_LEFT, prefixed, 0x1Eu, 0, 0, &lo, &hi);
        mem_w32(ptrc_va, lo);
        mem_w32(ptrc_va + 4u, hi);
        call_guest(cpu, IMP_TDES16_COPY_DES, prefixed, ptrc_va, 0, 0);
        cpu->r[13] = saved_sp;
    }
    mp_bt_set_name(cpu, eng, prefixed);
}

bool decomp_engine_bt_prefix_and_set_name(Cpu *cpu) {
    mp_bt_prefix_and_set_name(cpu, cpu->r[0]);
    return true;
}

/* ============================================================================
 * 0x1000BEC4: Restore saved BT name if flag eng[0x9C1] is set
 * ============================================================================ */
static void mp_bt_restore_saved_name(Cpu *cpu, uint32_t eng) {
    if (mem_r8(eng + 0x9C1u) == 0u) return;
    mp_bt_set_name(cpu, eng, eng + 0x9C4u);
}

bool decomp_engine_bt_restore_saved_name(Cpu *cpu) {
    mp_bt_restore_saved_name(cpu, cpu->r[0]);
    return true;
}

/* ============================================================================
 * 0x1000BEE8: BTSetName
 * ============================================================================ */
static uint32_t mp_bt_set_name(Cpu *cpu, uint32_t eng, uint32_t name_des) {
    if (mem_r32(eng + 0x33Cu) == 0u) {
        if ((mp_startup_comms(cpu, eng) & 0xFFu) == 0u) return 0u;
    }
    int32_t err = (int32_t)call_guest(cpu, IMP_GC2_SET_LOCAL_DEV_NAME,
                                      mem_r32(eng + 0x33Cu), name_des, 0, 0);
    if (err == 0) return 1u;
    mp_fatal_error(cpu, eng);
    return 0u;
}

bool decomp_engine_bt_set_name(Cpu *cpu) {
    cpu->r[0] = mp_bt_set_name(cpu, cpu->r[0], cpu->r[1]);
    return true;
}

/* ============================================================================
 * 0x1000BF44: BTIsPowerOn
 * ============================================================================ */
static uint32_t mp_bt_is_power_on(Cpu *cpu, uint32_t eng) {
    if (mem_r32(eng + 0x33Cu) == 0u) {
        if ((mp_startup_comms(cpu, eng) & 0xFFu) == 0u) return 0u;
    }
    uint32_t saved_sp = cpu->r[13];
    uint32_t state_va = saved_sp - 4u;
    cpu->r[13] = state_va;
    mem_w32(state_va, 0u);
    int32_t err = (int32_t)call_guest(cpu, IMP_GC2_BT_POWER_STATE,
                                      mem_r32(eng + 0x33Cu), state_va, 0, 0);
    uint32_t val = mem_r32(state_va);
    cpu->r[13] = saved_sp;
    if (err != 0) {
        mp_fatal_error(cpu, eng);
        return 0u;
    }
    return (val != 0u) ? 1u : 0u;
}

bool decomp_engine_bt_is_power_on(Cpu *cpu) {
    cpu->r[0] = mp_bt_is_power_on(cpu, cpu->r[0]);
    return true;
}

/* ============================================================================
 * 0x1000BFAC / 0x1000BFF4: Set / Toggle BT Power via Comms SM (states 24/25)
 * ============================================================================ */
static void mp_bt_set_power(Cpu *cpu, uint32_t eng, uint32_t enable) {
    if (mem_r32(eng + 0x33Cu) == 0u) {
        if ((mp_startup_comms(cpu, eng) & 0xFFu) == 0u) return;
    }
    mp_set_comms_state(cpu, eng, enable ? 25u : 24u, 1u);
}

bool decomp_engine_bt_set_power(Cpu *cpu) {
    mp_bt_set_power(cpu, cpu->r[0], cpu->r[1]);
    return true;
}

bool decomp_engine_bt_toggle_power(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    uint32_t on = mp_bt_is_power_on(cpu, eng) & 0xFFu;
    mp_bt_set_power(cpu, eng, on ? 0u : 1u);
    return true;
}

/* ============================================================================
 * 0x1000C020: Check existing BT connections, init comms, prompt if BT is off
 * 0x1000C0F8 (via thunk 0x10094CFC): IsCommsStateActive
 * ============================================================================ */
static uint32_t mp_bt_prepare_comms(Cpu *cpu, uint32_t eng, uint32_t pending_action) {
    mem_w32(eng + 0x31Cu, 0u);
    if (mp_bt_connections_existing_l(cpu, eng) != 0u) {
        uint32_t menu = mem_r32(eng + ENG_OFF_MENU_MGR);
        call_guest(cpu, 0x100503D0u, menu, 0u, 0, 0);
        mp_trace_log(eng, 0x2706u);
        mp_menu_push_page(cpu, eng, 0x444u);
        return 0u;
    }
    mp_reset_lobby(cpu, eng);
    if (mem_r32(eng + 0x33Cu) == 0u) {
        mp_startup_comms(cpu, eng);
    }
    if ((mp_bt_is_power_on(cpu, eng) & 0xFFu) != 0u) {
        return 1u;
    }
    mem_w32(eng + 0x31Cu, pending_action);
    mp_menu_push_page(cpu, eng, 0x443u);
    return 0u;
}

bool decomp_engine_bt_prepare_comms(Cpu *cpu) {
    cpu->r[0] = mp_bt_prepare_comms(cpu, cpu->r[0], cpu->r[1]);
    return true;
}

/* ============================================================================
 * 0x1000C108: SetCommsState(state, trigger_loop)
 * ============================================================================ */
static void mp_set_comms_state(Cpu *cpu, uint32_t eng, uint32_t state, uint32_t trigger_loop) {
    mem_w32(eng + 0x324u, 0u);
    mem_w32(eng + 0x314u, state);
    if (trigger_loop != 0u) {
        call_guest(cpu, 0x1000B86Cu, mem_r32(eng + 0x310u), 0, 0, 0);
    }
}

bool decomp_engine_set_comms_state(Cpu *cpu) {
    mp_set_comms_state(cpu, cpu->r[0], cpu->r[1], cpu->r[2]);
    return true;
}

/* ============================================================================
 * 0x1000C124: RunCommsStateMachine (26 states: 0..25)
 * Returns 0 if still running/waiting, 1 if complete/idle.
 * ============================================================================ */
static uint32_t mp_tick_advance_counter(Cpu *cpu, uint32_t eng) {
    uint32_t now = call_guest(cpu, IMP_USER_TICK_COUNT, 0, 0, 0, 0);
    if (now != mem_r32(eng + 0x328u)) {
        now = call_guest(cpu, IMP_USER_TICK_COUNT, 0, 0, 0, 0);
        mem_w32(eng + 0x328u, now);
        mem_w32(eng + 0x324u, mem_r32(eng + 0x324u) + 1u);
    }
    return mem_r32(eng + 0x324u);
}

static uint32_t mp_run_comms_sm(Cpu *cpu, uint32_t eng) {
    mem_w8(eng + 0x30Cu, 1u);
    uint32_t bt = mem_r32(eng + 0x33Cu);
    if (!bt) return 1u;

    uint32_t state = mem_r32(eng + 0x314u);
    switch (state) {
    case 0:
        mem_w32(eng + 0x324u, 0u);
        return 1u;

    case 24: { /* BT Power OFF */
        mp_trace_log(eng, 8500u);
        call_guest(cpu, IMP_GC2_SET_BT_POWER_STATE, bt, 0u, 0, 0);
        call_guest(cpu, 0x10050364u, mem_r32(eng + ENG_OFF_MENU_MGR), 0, 0, 0);
        mp_set_comms_state(cpu, eng, 0u, 0u);
        mp_trace_log(eng, 8501u);
        return 1u;
    }

    case 25: { /* BT Power ON */
        mp_trace_log(eng, 8600u);
        call_guest(cpu, IMP_GC2_SET_BT_POWER_STATE, bt, 1u, 0, 0);
        mp_set_comms_state(cpu, eng, 0u, 0u);
        mp_trace_log(eng, 8601u);
        uint32_t menu = mem_r32(eng + ENG_OFF_MENU_MGR);
        if ((call_guest(cpu, 0x10050638u, menu, 0x443u, 0, 0) & 0xFFu) != 0u) {
            uint32_t pending = mem_r32(eng + 0x31Cu);
            switch (pending) {
            case 0:
                mp_menu_clear_and_push(cpu, eng, 0x3E8u);
                break;
            case 1:
                call_guest(cpu, 0x1005021Cu, menu, 0u, 0, 0);
                mp_open_host_lobby(cpu, eng);
                break;
            case 2:
                call_guest(cpu, 0x1005021Cu, menu, 0u, 0, 0);
                mp_join_game(cpu, eng, 1u);
                break;
            case 3:
                call_guest(cpu, 0x1005021Cu, menu, 0u, 0, 0);
                call_guest(cpu, 0x10010544u, eng, 0, 0, 0);
                break;
            default:
                break;
            }
        } else {
            call_guest(cpu, 0x10050364u, menu, 0, 0, 0);
        }
        call_guest(cpu, 0x1000B248u, eng, 0, 0, 0); /* restart audio */
        return 1u;
    }

    case 1: { /* cs_declare */
        int32_t cnt = (int32_t)mem_r32(eng + 0x324u);
        mem_w32(eng + 0x324u, (uint32_t)(cnt + 1));
        if (cnt <= 9 || mem_r8(eng + 0x320u) != 0u) return 0u;

        mp_trace_log(eng, 3000u);
        mp_set_comms_state(cpu, eng, 0u, 0u);
        int32_t err = (int32_t)call_guest(cpu, IMP_GC2_DECLARE_REMOTE_DEV,
                                          mem_r32(eng + 0x33Cu), eng + 0x358u, 0, 0);
        if (err != 0) {
            mp_trace_log(eng, 3099u);
            mp_fatal_error(cpu, eng);
            return 1u;
        }
        mp_trace_log(eng, 3001u);
        mem_w32(eng + 0x16ECu, call_guest(cpu, IMP_USER_TICK_COUNT, 0, 0, 0, 0));
        return 1u;
    }

    case 2: { /* cs_connectClient */
        int32_t cnt = (int32_t)mem_r32(eng + 0x324u);
        mem_w32(eng + 0x324u, (uint32_t)(cnt + 1));
        if (cnt <= 9) return 0u;

        mp_trace_log(eng, 2700u);
        mp_set_comms_state(cpu, eng, 0u, 0u);
        int32_t err = (int32_t)call_guest(cpu, IMP_GC2_CONNECT, mem_r32(eng + 0x33Cu), 0, 0, 0);
        if (err != 0) {
            mp_trace_log(eng, 2799u);
            mp_fatal_error(cpu, eng);
            return 1u;
        }
        mp_trace_log(eng, 2701u);
        return 1u;
    }

    case 19: { /* Host connect newly declared clients (with timestamp) */
        if (mem_r32(eng + 0x324u) == 0u) {
            call_guest(cpu, 0x10050364u, mem_r32(eng + ENG_OFF_MENU_MGR), 0, 0, 0);
        }
        int32_t cnt = (int32_t)mem_r32(eng + 0x324u);
        mem_w32(eng + 0x324u, (uint32_t)(cnt + 1));
        if (cnt <= 1) return 0u;

        mp_trace_log(eng, 8000u);
        mp_set_comms_state(cpu, eng, 0u, 0u);
        for (uint32_t i = 1u; i <= 3u; i++) {
            uint32_t want = mem_r32(eng + 0x1698u + i * 4u);
            uint32_t cur = mem_r32(eng + 0x16A8u + i * 4u);
            if (want != cur && want == 1u) {
                mem_w32(eng + 0x16A8u + i * 4u, want);
                uint32_t cid = mem_r32(eng + 0x16BCu + i * 4u);
                int32_t err = (int32_t)call_guest(cpu, IMP_GC2_CONNECT_CLIENT,
                                                  mem_r32(eng + 0x33Cu), cid, 0, 0);
                if (err != 0) {
                    mp_trace_log(eng, 8099u);
                    mp_fatal_error(cpu, eng);
                } else {
                    mem_w32(eng + 0x16DCu + i * 4u,
                            call_guest(cpu, IMP_USER_TICK_COUNT, 0, 0, 0, 0));
                    mp_trace_log(eng, 8001u);
                }
            }
        }
        call_guest(cpu, 0x10050364u, mem_r32(eng + ENG_OFF_MENU_MGR), 0, 0, 0);
        return 1u;
    }

    case 20: { /* Host accept-and-hold client (send msg 9, wait 8 ticks, disconnect soft) */
        if ((int32_t)call_guest(cpu, IMP_GC2_CONNECTION_ROLE, bt, 0, 0, 0) != 2) return 1u;
        if (mem_r32(eng + 0x324u) == 0u) {
            mem_w32(eng + 0x324u, 1u);
            uint8_t pkt[8] = { 9, 0, 0, 0, 0, 0, 0, 0 };
            mp_send_8byte_pkt_to_clients(cpu, eng, pkt, 6u, 1101u, 1199u);
            return 0u;
        }
        if ((int32_t)mp_tick_advance_counter(cpu, eng) <= 7) return 0u;
        for (uint32_t i = 1u; i <= 3u; i++) {
            if (mem_r32(eng + 0x1840u + i * 4u) == 6u) {
                mp_trace_log(eng, 1102u);
                uint32_t cid = mem_r32(eng + 0x16BCu + i * 4u);
                call_guest(cpu, IMP_GC2_DISCONNECT_CLIENT, mem_r32(eng + 0x33Cu), cid, 0u, 0);
                mem_w32(eng + 0x1698u + i * 4u, 5u);
                mem_w32(eng + 0x16A8u + i * 4u, 5u);
                mem_w32(eng + 0x1840u + i * 4u, 2u);
            }
        }
        call_guest(cpu, 0x10050364u, mem_r32(eng + ENG_OFF_MENU_MGR), 0, 0, 0);
        mp_set_comms_state(cpu, eng, 0u, 0u);
        return 1u;
    }

    case 21: { /* cs_joinClient_Reject (msg 10, wait 8 ticks, disconnect hard) */
        if (mem_r32(eng + 0x324u) == 0u) {
            mem_w32(eng + 0x324u, 1u);
            if ((int32_t)call_guest(cpu, IMP_GC2_CONNECTION_ROLE, bt, 0, 0, 0) != 2) return 1u;
            uint8_t pkt[8] = { 10, 0, 0, 0, 0, 0, 0, 0 };
            mp_send_8byte_pkt_to_clients(cpu, eng, pkt, 7u, 1001u, 1099u);
            return 0u;
        }
        if ((int32_t)mp_tick_advance_counter(cpu, eng) <= 7) return 0u;
        for (uint32_t i = 1u; i <= 3u; i++) {
            if (mem_r32(eng + 0x1840u + i * 4u) == 7u) {
                mp_trace_log(eng, 1002u);
                uint32_t cid = mem_r32(eng + 0x16BCu + i * 4u);
                call_guest(cpu, IMP_GC2_DISCONNECT_CLIENT, mem_r32(eng + 0x33Cu), cid, 1u, 0);
                mem_w32(eng + 0x1698u + i * 4u, 0u);
                mem_w32(eng + 0x16A8u + i * 4u, 0u);
                mem_w32(eng + 0x16BCu + i * 4u, 0xFFu);
                mem_w32(eng + 0x1840u + i * 4u, 0u);
            }
        }
        call_guest(cpu, 0x10050364u, mem_r32(eng + ENG_OFF_MENU_MGR), 0, 0, 0);
        mp_set_comms_state(cpu, eng, 0u, 0u);
        return 1u;
    }

    case 23: { /* Disconnect timed-out / state-8 clients after 8 ticks */
        if ((int32_t)mp_tick_advance_counter(cpu, eng) <= 7) return 0u;
        for (uint32_t i = 1u; i <= 3u; i++) {
            if (mem_r32(eng + 0x1840u + i * 4u) == 8u) {
                mp_trace_log(eng, 8002u);
                uint32_t cid = mem_r32(eng + 0x16BCu + i * 4u);
                call_guest(cpu, IMP_GC2_DISCONNECT_CLIENT, mem_r32(eng + 0x33Cu), cid, 1u, 0);
                mem_w32(eng + 0x1698u + i * 4u, 0u);
                mem_w32(eng + 0x16A8u + i * 4u, 0u);
                mem_w32(eng + 0x16BCu + i * 4u, 0xFFu);
                mem_w32(eng + 0x16F0u + i * 4u, 0u);
                mem_w32(eng + 0x16DCu + i * 4u, 0u);
                mem_w32(eng + 0x1840u + i * 4u, 0u);
            }
        }
        call_guest(cpu, 0x10050364u, mem_r32(eng + ENG_OFF_MENU_MGR), 0, 0, 0);
        mp_set_comms_state(cpu, eng, 0u, 0u);
        return 1u;
    }

    case 22: { /* cs_joinClient_Kick (msg 11, wait 8 ticks, disconnect hard) */
        if (mem_r32(eng + 0x324u) == 0u) {
            mem_w32(eng + 0x324u, 1u);
            if ((int32_t)call_guest(cpu, IMP_GC2_CONNECTION_ROLE, bt, 0, 0, 0) != 2) return 1u;
            uint8_t pkt[8] = { 11, 0, 0, 0, 0, 0, 0, 0 };
            mp_send_8byte_pkt_to_clients(cpu, eng, pkt, 9u, 1001u, 1099u);
            return 0u;
        }
        if ((int32_t)mp_tick_advance_counter(cpu, eng) <= 7) return 0u;
        for (uint32_t i = 1u; i <= 3u; i++) {
            if (mem_r32(eng + 0x1840u + i * 4u) == 9u) {
                mp_trace_log(eng, 1002u);
                uint32_t cid = mem_r32(eng + 0x16BCu + i * 4u);
                call_guest(cpu, IMP_GC2_DISCONNECT_CLIENT, mem_r32(eng + 0x33Cu), cid, 1u, 0);
                mem_w32(eng + 0x1698u + i * 4u, 0u);
                mem_w32(eng + 0x16A8u + i * 4u, 0u);
                mem_w32(eng + 0x16BCu + i * 4u, 0xFFu);
                mem_w32(eng + 0x1840u + i * 4u, 0u);
            }
        }
        call_guest(cpu, 0x10050364u, mem_r32(eng + ENG_OFF_MENU_MGR), 0, 0, 0);
        mp_set_comms_state(cpu, eng, 0u, 0u);
        return 1u;
    }

    case 4: { /* Host connect pending clients (non-timestamped) */
        if (mem_r32(eng + 0x324u) == 0u) {
            call_guest(cpu, 0x10050364u, mem_r32(eng + ENG_OFF_MENU_MGR), 0, 0, 0);
        }
        int32_t cnt = (int32_t)mem_r32(eng + 0x324u);
        mem_w32(eng + 0x324u, (uint32_t)(cnt + 1));
        if (cnt <= 1) return 0u;

        mp_trace_log(eng, 5000u);
        mp_set_comms_state(cpu, eng, 0u, 0u);
        for (uint32_t i = 1u; i <= 3u; i++) {
            uint32_t want = mem_r32(eng + 0x1698u + i * 4u);
            uint32_t cur = mem_r32(eng + 0x16A8u + i * 4u);
            if (want != cur && want == 1u) {
                mem_w32(eng + 0x16A8u + i * 4u, want);
                uint32_t cid = mem_r32(eng + 0x16BCu + i * 4u);
                int32_t err = (int32_t)call_guest(cpu, IMP_GC2_CONNECT_CLIENT,
                                                  mem_r32(eng + 0x33Cu), cid, 0, 0);
                if (err != 0) {
                    mp_trace_log(eng, 5099u);
                    mp_fatal_error(cpu, eng);
                } else {
                    mp_trace_log(eng, 5001u);
                }
            }
        }
        call_guest(cpu, 0x10050364u, mem_r32(eng + ENG_OFF_MENU_MGR), 0, 0, 0);
        return 1u;
    }

    case 3: { /* Check whether all declared clients are connected -> state 5 */
        int32_t cnt = (int32_t)mem_r32(eng + 0x324u);
        mem_w32(eng + 0x324u, (uint32_t)(cnt + 1));
        if (cnt <= 1) return 0u;

        mp_set_comms_state(cpu, eng, 0u, 0u);
        for (uint32_t i = 1u; i <= 3u; i++) {
            uint32_t want = mem_r32(eng + 0x1698u + i * 4u);
            uint32_t cur = mem_r32(eng + 0x16A8u + i * 4u);
            if (want != cur && want == 2u) {
                mem_w32(eng + 0x16A8u + i * 4u, want);
            }
        }
        uint32_t all_ready = 1u;
        for (uint32_t i = 0u; i <= 3u; i++) {
            uint32_t st = mem_r32(eng + 0x1840u + i * 4u);
            if (st == 2u) {
                if (mem_r32(eng + 0x16A8u + i * 4u) != 2u) all_ready = 0u;
            } else if (st == 4u || st == 5u || st == 6u) {
                all_ready = 0u;
            }
        }
        if (all_ready) {
            mp_set_comms_state(cpu, eng, 5u, 1u);
        }
        call_guest(cpu, 0x10050364u, mem_r32(eng + ENG_OFF_MENU_MGR), 0, 0, 0);
        return 1u;
    }

    case 5: { /* cs_welcomeClients */
        uint32_t now = call_guest(cpu, IMP_USER_TICK_COUNT, 0, 0, 0, 0);
        if (now == mem_r32(eng + 0x328u)) return 0u;
        now = call_guest(cpu, IMP_USER_TICK_COUNT, 0, 0, 0, 0);
        mem_w32(eng + 0x328u, now);
        uint32_t tick = mem_r32(eng + 0x324u) + 1u;
        mem_w32(eng + 0x324u, tick);

        uint32_t step = tick - 1u;
        if (step == 0u) {
            mp_bt_restore_saved_name(cpu, eng);
            return 0u;
        } else if (step >= 1u && step <= 3u) {
            if (mem_r32(eng + 0x1840u + step * 4u) == 2u) {
                mp_send_parms(cpu, eng, step);
            }
            call_guest(cpu, 0x10050364u, mem_r32(eng + ENG_OFF_MENU_MGR), 0, 0, 0);
            return 0u;
        } else if (step == 7u) {
            mp_menu_clear_and_push(cpu, eng, 0x40Eu);
            mp_set_comms_state(cpu, eng, 0u, 0u);
            call_guest(cpu, 0x10050364u, mem_r32(eng + ENG_OFF_MENU_MGR), 0, 0, 0);
            return 1u;
        }
        return 0u;
    }

    case 18: { /* cs_dropClientsBackToLobby */
        uint32_t saved_sp = cpu->r[13];
        uint32_t pkt_va = saved_sp - 8u;
        uint32_t des_va = saved_sp - 16u;
        cpu->r[13] = des_va;
        mem_w8(pkt_va + 0u, 13u);
        for (uint32_t i = 1u; i < 8u; i++) mem_w8(pkt_va + i, 0u);
        call_guest(cpu, IMP_TPTRC8_CTOR, des_va, pkt_va, 8u, 0);

        for (uint32_t i = 1u; i <= 3u; i++) {
            if (mem_r32(eng + 0x1698u + i * 4u) == 2u) {
                uint32_t cid = mem_r32(eng + 0x16BCu + i * 4u);
                if (cid != 0xFFu) {
                    int32_t err = (int32_t)call_guest(cpu, IMP_GC2_SEND_DATA_TO,
                                                      mem_r32(eng + 0x33Cu), cid, des_va, 0);
                    if (err != 0) mp_fatal_error(cpu, eng);
                }
            }
        }
        cpu->r[13] = saved_sp;

        if ((int32_t)mp_tick_advance_counter(cpu, eng) <= 3) return 0u;
        for (uint32_t i = 1u; i <= 3u; i++) {
            uint32_t conn_st = mem_r32(eng + 0x1698u + i * 4u);
            if (conn_st == 2u) {
                uint32_t cid = mem_r32(eng + 0x16BCu + i * 4u);
                call_guest(cpu, IMP_GC2_DISCONNECT_CLIENT, mem_r32(eng + 0x33Cu), cid, 0u, 0);
                mem_w32(eng + 0x1698u + i * 4u, 5u);
                mem_w32(eng + 0x16A8u + i * 4u, 5u);
                mem_w32(eng + 0x1840u + i * 4u, 2u);
                mem_w32(eng + 0x16DCu + i * 4u, call_guest(cpu, IMP_USER_TICK_COUNT, 0, 0, 0, 0));
            }
        }
        if ((int32_t)mem_r32(eng + 0x324u) <= 7) return 0u;
        mp_set_comms_state(cpu, eng, 0x11u, 1u);
        return 1u;
    }

    case 7: { /* Wait for menus closed, enter gameplay state 0x10 */
        mp_trace_log(eng, 6000u);
        if ((int32_t)mp_tick_advance_counter(cpu, eng) <= 7) return 0u;
        uint32_t cur_page = call_guest(cpu, 0x100507B4u, mem_r32(eng + ENG_OFF_MENU_MGR), 0, 0, 0);
        mem_w8(eng + 0x322u, 0u);
        if (cur_page == 0u) {
            engine_set_state(cpu, eng, 0x10);
            uint32_t view = mem_r32(eng + ENG_OFF_VIEW);
            if (mem_r32(view + 0x4Cu) != 0u) {
                mp_set_comms_state(cpu, eng, 6u, 1u);
            } else {
                mp_pause(cpu, eng, 1u);
            }
            return 1u;
        }
        mp_trace_log(eng, 6002u);
        return 0u;
    }

    case 8: { /* cs_pause — broadcast/send msg 3 */
        int32_t role = (int32_t)call_guest(cpu, IMP_GC2_CONNECTION_ROLE, bt, 0, 0, 0);
        uint32_t saved_sp = cpu->r[13];
        uint32_t pkt_va = saved_sp - 8u;
        uint32_t des_va = saved_sp - 16u;
        cpu->r[13] = des_va;
        for (uint32_t i = 0u; i < 8u; i++) mem_w8(pkt_va + i, 0u);
        mem_w8(pkt_va + 0u, 3u);
        mem_w8(pkt_va + 1u, mem_r8(eng + 0x32Cu));
        call_guest(cpu, IMP_TPTRC8_CTOR, des_va, pkt_va, 8u, 0);

        if (role == 2) {
            for (uint32_t i = 1u; i <= 3u; i++) {
                if (i != mem_r8(eng + 0x32Cu)) {
                    uint32_t cid = mem_r32(eng + 0x16BCu + i * 4u);
                    if (cid != 0xFFu) {
                        int32_t err = (int32_t)call_guest(cpu, IMP_GC2_SEND_DATA_TO,
                                                          mem_r32(eng + 0x33Cu), cid, des_va, 0);
                        if (err != 0) {
                            mp_trace_log(eng, 1099u);
                            mp_fatal_error(cpu, eng);
                        }
                    }
                }
            }
        } else {
            int32_t err = (int32_t)call_guest(cpu, IMP_GC2_SEND_DATA,
                                              mem_r32(eng + 0x33Cu), des_va, 0, 0);
            if (err != 0) {
                mp_trace_log(eng, 1098u);
                mp_fatal_error(cpu, eng);
            }
        }
        cpu->r[13] = saved_sp;
        return 1u;
    }

    case 9: { /* cs_endgame — show end page, send endgame pkt, transition to state 15 */
        mem_w8(eng + 0x322u, 1u);
        int32_t role = (int32_t)call_guest(cpu, IMP_GC2_CONNECTION_ROLE, bt, 0, 0, 0);
        if (role == 2) {
            mp_trace_log(eng, 1200u);
            if (mem_r8(eng + 0x32Du) == 0u) {
                mp_menu_clear_and_push(cpu, eng, 0x45Eu);
            } else {
                mp_menu_clear_and_push(cpu, eng, 0x45Du);
            }
        } else {
            mp_trace_log(eng, 1210u);
            mp_menu_clear_and_push(cpu, eng, 0x45Du);
        }
        mp_send_endgame(cpu, eng);
        mp_set_comms_state(cpu, eng, 0x0Fu, 0u);
        return 1u;
    }

    case 15: { /* Delayed disconnect all */
        int32_t cnt = (int32_t)mem_r32(eng + 0x324u);
        mem_w32(eng + 0x324u, (uint32_t)(cnt + 1));
        if (cnt <= 1) return 0u;
        mp_disconnect_all(cpu, eng);
        mp_set_comms_state(cpu, eng, 0u, 0u);
        return 1u;
    }

    case 10: { /* cs_continueClient — send msg 12, push wait page 0x3F5, go to state 11 */
        uint32_t saved_sp = cpu->r[13];
        uint32_t pkt_va = saved_sp - 8u;
        uint32_t des_va = saved_sp - 16u;
        cpu->r[13] = des_va;
        mem_w8(pkt_va + 0u, 12u);
        for (uint32_t i = 1u; i < 8u; i++) mem_w8(pkt_va + i, 0u);
        call_guest(cpu, IMP_TPTRC8_CTOR, des_va, pkt_va, 8u, 0);
        int32_t err = (int32_t)call_guest(cpu, IMP_GC2_SEND_DATA, bt, des_va, 0, 0);
        cpu->r[13] = saved_sp;
        if (err != 0) mp_fatal_error(cpu, eng);

        mp_menu_clear_and_push(cpu, eng, 0x3F5u);
        mp_set_comms_state(cpu, eng, 0x0Bu, 1u);
        return 1u;
    }

    case 11: /* cs_continueClientWaiting */
        return 1u;

    case 12: { /* cs_continueHost */
        for (uint32_t i = 0u; i <= 3u; i++) mem_w8(eng + 0x16B8u + i, 0u);
        mp_continue_game(cpu, eng);
        return 1u;
    }

    case 13: { /* cs_continueHostWaiting */
        if ((int32_t)mp_tick_advance_counter(cpu, eng) <= 7) return 0u;
        uint32_t all_ack = 1u;
        for (uint32_t i = 1u; i <= 3u; i++) {
            if (mem_r32(eng + 0x16BCu + i * 4u) != 0xFFu && mem_r8(eng + 0x16B8u + i) == 0u) {
                all_ack = 0u;
            }
        }
        if (!all_ack) return 0u;
        mp_continue_game(cpu, eng);
        mp_set_comms_state(cpu, eng, 0x0Eu, 1u);
        return 1u;
    }

    case 14: { /* cs_continueGame */
        if ((int32_t)mp_tick_advance_counter(cpu, eng) <= 7) return 0u;
        if (mem_r8(eng + 0x338u) != 0u) {
            mp_continue_game(cpu, eng);
        }
        if (mem_r8(eng + 0x1724u) == 0u) return 0u;
        call_guest(cpu, 0x100503D0u, mem_r32(eng + ENG_OFF_MENU_MGR), 0u, 0, 0);
        mp_set_comms_state(cpu, eng, 6u, 1u);
        call_guest(cpu, 0x10014020u, eng, 0, 0, 0); /* resume_from_menu */
        mem_w8(eng + 0x1724u, 0u);
        return 1u;
    }

    case 16: { /* cs_selectDevice — 3-step discovery startup */
        uint32_t step = mem_r32(eng + 0x324u);
        mem_w32(eng + 0x324u, step + 1u);
        if (step == 0u) {
            mem_w8(eng + 0x320u, 1u);
            delete_virtual_obj(cpu, mem_r32(eng + 0x340u));
            mem_w32(eng + 0x340u, 0u);
            return 0u;
        } else if (step == 1u) {
            uint32_t disc = call_guest(cpu, IMP_GCX_DISC_NEW_L, eng + 0x0Cu, 0u, 0, 0);
            mem_w32(eng + 0x340u, disc);
            return 0u;
        } else if (step == 2u) {
            call_guest(cpu, IMP_GCX_DISC_START_L, mem_r32(eng + 0x340u), 0, 0, 0);
            mp_set_comms_state(cpu, eng, 0u, 0u);
            return 1u;
        }
        return 1u;
    }

    case 17: { /* Re-enable host accept mode after 10 ticks */
        int32_t cnt = (int32_t)mem_r32(eng + 0x324u);
        mem_w32(eng + 0x324u, (uint32_t)(cnt + 1));
        if (cnt <= 9) return 0u;
        if (mem_r32(eng + 0x33Cu) != 0u) {
            call_guest(cpu, IMP_GC2_SET_HOST_ACCEPT, mem_r32(eng + 0x33Cu), 1u, 0, 0);
        }
        mp_set_comms_state(cpu, eng, 0u, 0u);
        return 1u;
    }

    case 6:
    default:
        return 1u;
    }
}

bool decomp_engine_run_comms_sm(Cpu *cpu) {
    cpu->r[0] = mp_run_comms_sm(cpu, cpu->r[0]);
    return true;
}

/* ============================================================================
 * 0x1000D4E0: Send endgame packet (msg 6) to clients or host
 * ============================================================================ */
static void mp_send_endgame(Cpu *cpu, uint32_t eng) {
    uint32_t bt = mem_r32(eng + 0x33Cu);
    if (!bt) return;

    int32_t role = (int32_t)call_guest(cpu, IMP_GC2_CONNECTION_ROLE, bt, 0, 0, 0);
    uint32_t saved_sp = cpu->r[13];
    uint32_t pkt_va = saved_sp - 8u;
    uint32_t des_va = saved_sp - 16u;
    cpu->r[13] = des_va;

    for (uint32_t i = 0u; i < 8u; i++) mem_w8(pkt_va + i, 0u);
    mem_w8(pkt_va + 0u, 6u);
    mem_w8(pkt_va + 1u, mem_r8(eng + 0x32Du));
    call_guest(cpu, IMP_TPTRC8_CTOR, des_va, pkt_va, 8u, 0);

    if (role == 2) {
        for (uint32_t i = 1u; i <= 3u; i++) {
            uint32_t cid = mem_r32(eng + 0x16BCu + i * 4u);
            if (cid != 0xFFu) {
                int32_t err = (int32_t)call_guest(cpu, IMP_GC2_SEND_DATA_TO,
                                                  mem_r32(eng + 0x33Cu), cid, des_va, 0);
                if (err != 0) mp_fatal_error(cpu, eng);
            }
        }
    } else {
        int32_t err = (int32_t)call_guest(cpu, IMP_GC2_SEND_DATA, bt, des_va, 0, 0);
        if (err != 0) mp_fatal_error(cpu, eng);
    }
    cpu->r[13] = saved_sp;
}

bool decomp_engine_mp_send_endgame(Cpu *cpu) {
    mp_send_endgame(cpu, cpu->r[0]);
    return true;
}

/* ============================================================================
 * 0x1000D620: HasPendingTick — tick_read_idx != tick_write_idx
 * ============================================================================ */
bool decomp_engine_mp_has_pending_tick(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    uint8_t rd = mem_r8(eng + 0x1819Cu);
    uint8_t wr = mem_r8(eng + 0x1819Du);
    cpu->r[0] = (rd != wr) ? 1u : 0u;
    return true;
}

/* ============================================================================
 * 0x1000D644: StepMpTick — lockstep input dispatch & replay buffer advance
 * ============================================================================ */
bool decomp_engine_mp_step_tick(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    if (mem_r8(eng + 0x338u) != 0u) {
        mp_kp_update(cpu, eng);
        mp_send_tick(cpu, eng);

        uint32_t buf_idx = mem_r32(eng + 0x1720u);
        uint32_t pbase = eng + (buf_idx << 3);
        uint8_t k0 = mem_r8(pbase + 0x170Du);
        uint8_t k1 = mem_r8(pbase + 0x170Eu);
        uint8_t k2 = mem_r8(pbase + 0x170Fu);
        uint8_t k3 = mem_r8(pbase + 0x1710u);

        mp_apply_player_keys(cpu, eng, 0u, k0);
        mp_apply_player_keys(cpu, eng, 1u, k1);
        mp_apply_player_keys(cpu, eng, 2u, k2);
        mp_apply_player_keys(cpu, eng, 3u, k3);

        /* Re-read from buf_idx in case anything mutated (matches original) */
        uint8_t rd = mem_r8(eng + 0x1819Cu);
        uint32_t hist_off = eng + 0x1829Eu + ((uint32_t)rd << 2);
        buf_idx = mem_r32(eng + 0x1720u);
        mem_w8(hist_off + 0u, mem_r8(eng + (buf_idx << 3) + 0x170Du));
        buf_idx = mem_r32(eng + 0x1720u);
        mem_w8(hist_off + 1u, mem_r8(eng + (buf_idx << 3) + 0x170Eu));
        buf_idx = mem_r32(eng + 0x1720u);
        mem_w8(hist_off + 2u, mem_r8(eng + (buf_idx << 3) + 0x170Fu));
        buf_idx = mem_r32(eng + 0x1720u);
        mem_w8(hist_off + 3u, mem_r8(eng + (buf_idx << 3) + 0x1710u));

        uint8_t wr = mem_r8(eng + 0x1819Du);
        uint8_t old_rd = mem_r8(eng + 0x1819Cu);
        mem_w8(eng + 0x1819Cu, (uint8_t)(old_rd + 1u));
        mem_w8(eng + 0x1819Eu + wr, old_rd);

        wr = mem_r8(eng + 0x1819Du);
        mem_w32(eng + 0x186A0u + ((uint32_t)wr << 2), mem_r32(eng + 0x18B90u));
        mem_w8(eng + 0x1819Du, (uint8_t)(wr + 1u));
    } else {
        uint8_t rd = mem_r8(eng + 0x1819Cu);
        mem_w32(eng + 0x18B90u, mem_r32(eng + 0x186A0u + ((uint32_t)rd << 2)));
        uint8_t idx = mem_r8(eng + 0x1819Cu);
        mem_w8(eng + 0x1819Cu, (uint8_t)(idx + 1u));

        uint32_t hist_off = eng + 0x1829Eu + ((uint32_t)idx << 2);
        mp_apply_player_keys(cpu, eng, 0u, mem_r8(hist_off + 0u));
        mp_apply_player_keys(cpu, eng, 1u, mem_r8(hist_off + 1u));
        mp_apply_player_keys(cpu, eng, 2u, mem_r8(hist_off + 2u));
        mp_apply_player_keys(cpu, eng, 3u, mem_r8(hist_off + 3u));
    }
    return true;
}

/* ============================================================================
 * 0x1000D8C4 / 0x1000D908: startUpCommsL / startUpComms (TRAP)
 * ============================================================================ */
bool decomp_engine_mp_startup_comms_l(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    mp_trace_log(eng, 100u);
    mem_w8(eng + 0x1724u, 0u);
    uint32_t uid = mem_r32(RODATA_GAME_UID_PTR);
    uint32_t bt = call_guest(cpu, IMP_GC2_NEW_L, eng + 8u, uid, 0, 0);
    mem_w32(eng + 0x33Cu, bt);
    return true;
}

static uint32_t mp_startup_comms(Cpu *cpu, uint32_t eng) {
    int32_t err = trap_call_mp(cpu, 0x1000D8C4u, eng, 0, 0, 0);
    if (err == 0) return 1u;
    mp_fatal_error(cpu, eng);
    return 0u;
}

bool decomp_engine_mp_startup_comms(Cpu *cpu) {
    cpu->r[0] = mp_startup_comms(cpu, cpu->r[0]);
    return true;
}

/* ============================================================================
 * 0x1000D96C: ShutdownComms
 * ============================================================================ */
bool decomp_engine_mp_shutdown_comms(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    delete_virtual_obj(cpu, mem_r32(eng + 0x340u));
    mem_w32(eng + 0x340u, 0u);

    uint32_t bt = mem_r32(eng + 0x33Cu);
    if (bt) {
        call_guest(cpu, IMP_GC2_DISCONNECT, bt, 0, 0, 0);
        delete_virtual_obj(cpu, mem_r32(eng + 0x33Cu));
    }
    mem_w32(eng + 0x33Cu, 0u);
    return true;
}

/* ============================================================================
 * 0x1000D9D4: ResetLobby
 * ============================================================================ */
static void mp_reset_lobby(Cpu *cpu, uint32_t eng) {
    mp_trace_log(eng, 300u);
    for (uint32_t i = 0u; i <= 3u; i++) {
        mem_w32(eng + 0x1698u + i * 4u, 0u);
        mem_w32(eng + 0x16A8u + i * 4u, 0u);
    }
    mem_w8(eng + 0x320u, 0u);
    mp_set_comms_state(cpu, eng, 0u, 0u);
    mem_w8(eng + 0x32Eu, 0u);
}

bool decomp_engine_mp_reset_lobby(Cpu *cpu) {
    mp_reset_lobby(cpu, cpu->r[0]);
    return true;
}

/* ============================================================================
 * 0x1000DA48: OpenHostLobby (push menu page 0x3F4)
 * ============================================================================ */
static void mp_open_host_lobby(Cpu *cpu, uint32_t eng) {
    mp_menu_push_page(cpu, eng, 0x3F4u);
}

bool decomp_engine_mp_open_host_lobby(Cpu *cpu) {
    mp_open_host_lobby(cpu, cpu->r[0]);
    return true;
}

/* ============================================================================
 * 0x1000DA80: mp_hostGame
 * ============================================================================ */
bool decomp_engine_mp_host_game(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    mp_trace_log(eng, 400u);
    if ((mp_bt_prepare_comms(cpu, eng, 1u) & 0xFFu) == 0u) return true;

    mem_w32(eng + 0x1D10u, mem_r32(eng + 0x1D08u));
    mem_w32(eng + 0x1D14u, mem_r32(eng + 0x1D0Cu));
    mem_w8(eng + 0x338u, 1u);
    mem_w8(eng + 0x318u, 1u);
    call_guest(cpu, 0x1000B8FCu, eng, 0, 0, 0); /* clear_mp_buffers */

    int32_t err = trap_call_mp(cpu, IMP_GC2_START_HOST_L, mem_r32(eng + 0x33Cu), 0u, 0, 0);
    if (err != 0) {
        mp_trace_log(eng, 490u);
        mp_fatal_error(cpu, eng);
        return true;
    }

    mp_bt_prefix_and_set_name(cpu, eng);

    /* Copy selected level name UTF-16 string from level table to eng+0x17BC */
    int32_t total_lvls = (int32_t)mem_r32(eng + 0x1D90u);
    int32_t lvl_idx = (int32_t)mem_r32(eng + 0x1D84u);
    if (lvl_idx < 0 || lvl_idx >= total_lvls) {
        int32_t first_mp = (int32_t)mem_r32(eng + 0x1D88u);
        lvl_idx = (first_mp >= 0 && first_mp < total_lvls) ? first_mp : 0;
        mem_w32(eng + 0x1D84u, (uint32_t)lvl_idx);
    }
    if (total_lvls > 0 && lvl_idx >= 0 && lvl_idx < total_lvls) {
        uint32_t src = eng + ((uint32_t)lvl_idx << 8) + 0x1F34u;
        uint32_t dst = eng + 0x17BCu;
        for (;;) {
            uint16_t ch = mem_r16(src);
            mem_w16(dst, ch);
            src += 2u;
            dst += 2u;
            if (ch == 0u) break;
        }
    } else {
        mem_w16(eng + 0x17BCu, 0u);
    }

    call_guest(cpu, IMP_TDES16_COPY_DES, eng + 0x380u, eng + 0x9C4u, 0, 0);
    for (uint32_t i = 0u; i <= 3u; i++) {
        mem_w32(eng + 0x1698u + i * 4u, 0u);
        mem_w32(eng + 0x16A8u + i * 4u, 0u);
        mem_w32(eng + 0x1840u + i * 4u, 0u);
        mem_w32(eng + 0x16BCu + i * 4u, 0xFFu);
        mem_w32(eng + 0x16CCu + i * 4u, 0xFFu);
    }

    mem_w32(eng + 0x1850u, mem_r32(RODATA_DEFAULT_SLOTS + 0u));
    mem_w32(eng + 0x1854u, mem_r32(RODATA_DEFAULT_SLOTS + 4u));
    mem_w32(eng + 0x1858u, mem_r32(RODATA_DEFAULT_SLOTS + 8u));
    mem_w32(eng + 0x185Cu, mem_r32(RODATA_DEFAULT_SLOTS + 12u));

    mp_set_comms_state(cpu, eng, 0x11u, 1u);

    mem_w32(eng + 0x1698u, 2u);
    mem_w32(eng + 0x16A8u, 2u);
    mem_w32(eng + 0x1840u, 2u);
    mem_w32(eng + 0x17A4u, 0u);

    call_guest(cpu, IMP_TDES8_COPY_DES, eng + 0xDD8u, eng + 0x358u, 0, 0);
    call_guest(cpu, IMP_TDES16_COPY_DES, eng + 0xE00u, eng + 0x380u, 0, 0);

    uint8_t pid = mem_r8(eng + 0x17A4u);
    uint32_t snake0 = mem_r32(eng + 0x18F4u);
    mem_w8(snake0 + 0xC5Cu, pid);
    return true;
}

/* ============================================================================
 * 0x1000DCB4: mp_joinGame
 * ============================================================================ */
static void mp_join_game(Cpu *cpu, uint32_t eng, uint32_t do_discover) {
    mp_trace_log(eng, 500u);
    if ((mp_bt_prepare_comms(cpu, eng, 2u) & 0xFFu) == 0u) return;

    mem_w8(eng + 0x338u, 0u);
    mem_w8(eng + 0x318u, 1u);
    mem_w8(eng + 0x319u, 0u);
    call_guest(cpu, 0x1000B8FCu, eng, 0, 0, 0);

    int32_t err = trap_call_mp(cpu, IMP_GC2_START_CLIENT_L, mem_r32(eng + 0x33Cu), 0u, 0, 0);
    if (do_discover != 0u) {
        if (err == 0) {
            mp_start_discovery(cpu, eng, 1u);
        } else {
            mp_fatal_error(cpu, eng);
        }
    } else {
        uint32_t saved_sp = cpu->r[13];
        uint32_t dev_va = saved_sp - 0x230u;
        cpu->r[13] = dev_va;
        for (uint32_t off = 0u; off < 0x230u; off += 4u) {
            mem_w32(dev_va + off, mem_r32(eng + 0x588u + off));
        }
        mp_connect_device(cpu, eng, dev_va);
        cpu->r[13] = saved_sp;
    }
}

bool decomp_engine_mp_join_game(Cpu *cpu) {
    mp_join_game(cpu, cpu->r[0], cpu->r[1]);
    return true;
}

/* ============================================================================
 * 0x1000DDB4: ConnectToDevice(dev_info)
 * ============================================================================ */
static void mp_connect_device(Cpu *cpu, uint32_t eng, uint32_t dev_info_va) {
    mp_trace_log(eng, 600u);
    if (mem_r32(eng + 0x33Cu) == 0u) return;

    mp_stop_discovery(cpu, eng);
    call_guest(cpu, IMP_TDES8_COPY_DES, eng + 0x358u, dev_info_va, 0, 0);
    call_guest(cpu, IMP_TDES16_COPY_DES, eng + 0x380u, dev_info_va + 0x28u, 0, 0);
    call_guest(cpu, IMP_TDES8_COPY_DES, eng + 0x588u, eng + 0x358u, 0, 0);
    call_guest(cpu, IMP_TDES16_COPY_DES, eng + 0x5B0u, eng + 0x380u, 0, 0);
    mp_set_comms_state(cpu, eng, 1u, 1u);
}

bool decomp_engine_mp_connect_device(Cpu *cpu) {
    mp_connect_device(cpu, cpu->r[0], cpu->r[1]);
    return true;
}

/* ============================================================================
 * 0x1000DE30: mp_hostConnect
 * ============================================================================ */
bool decomp_engine_mp_host_connect(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    mp_trace_log(eng, 700u);
    uint32_t bt = mem_r32(eng + 0x33Cu);
    if (!bt) return true;
    int32_t err = (int32_t)call_guest(cpu, IMP_GC2_CONNECT, bt, 0, 0, 0);
    if (err != 0) {
        mp_trace_log(eng, 791u);
        mp_fatal_error(cpu, eng);
    } else {
        mp_trace_log(eng, 701u);
    }
    return true;
}

/* ============================================================================
 * 0x1000DE9C: mp_DeclarePlayers
 * ============================================================================ */
bool decomp_engine_mp_declare_players(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    mem_w8(eng + 0x183Cu, 1u);
    uint32_t human_cnt = 1u;

    for (uint32_t i = 1u; i <= 3u; i++) {
        uint32_t st = mem_r32(eng + 0x1840u + i * 4u);
        if (st == 2u) {
            human_cnt++;
            mem_w8(eng + 0x183Cu, (uint8_t)(mem_r8(eng + 0x183Cu) + 1u));
        } else if (st == 3u) {
            mem_w8(eng + 0x183Cu, (uint8_t)(mem_r8(eng + 0x183Cu) + 1u));
        }
    }

    if (mem_r8(eng + 0x183Cu) == 1u) return true;

    for (uint32_t i = 1u; i <= 3u; i++) {
        if (mem_r32(eng + 0x1840u + i * 4u) == 2u) {
            uint32_t cid = mem_r32(eng + 0x16BCu + i * 4u);
            int32_t err = (int32_t)call_guest(cpu, IMP_GC2_CONNECT_CLIENT,
                                              mem_r32(eng + 0x33Cu), cid, 0, 0);
            if (err != 0) mp_fatal_error(cpu, eng);
        }
    }

    if (human_cnt > 1u) {
        uint32_t menu = mem_r32(eng + ENG_OFF_MENU_MGR);
        uint32_t cur_page = call_guest(cpu, 0x100507B4u, menu, 0, 0, 0);

        uint32_t item2 = call_guest(cpu, 0x10052878u, cur_page, 2u, 0, 0);
        call_vtable(cpu, item2, 0x18u, 0, 0);
        call_vtable(cpu, item2, 0x10u, 0, 0);

        uint32_t itemC1 = call_guest(cpu, 0x10052878u, cur_page, 0xC1u, 0, 0);
        call_vtable(cpu, itemC1, 0x14u, 0, 0);
        call_vtable(cpu, itemC1, 0x10u, 0, 0);

        uint32_t item25 = call_guest(cpu, 0x10052878u, cur_page, 0x25u, 0, 0);
        call_guest(cpu, 0x10050734u, menu, item25, 0, 0);
        call_guest(cpu, 0x10050364u, menu, 0, 0, 0);
    } else {
        mp_menu_clear_and_push(cpu, eng, 0x40Eu);
    }
    return true;
}

/* ============================================================================
 * 0x1000E040 / 0x1000E1AC: Start / Stop Bluetooth Device Discovery
 * ============================================================================ */
static void mp_start_discovery(Cpu *cpu, uint32_t eng, uint32_t filter_6r45) {
    mp_trace_log(eng, 800u);
    if (mem_r8(eng + 0x320u) != 0u) {
        mp_trace_log(eng, 891u);
        mp_menu_push_page(cpu, eng, 0x444u);
        return;
    }

    mem_w8(eng + 0x321u, (uint8_t)filter_6r45);
    uint32_t menu = mem_r32(eng + ENG_OFF_MENU_MGR);
    uint32_t page = call_guest(cpu, 0x100501E8u, menu, 0x40Bu, 0, 0);

    uint32_t item41 = call_guest(cpu, 0x10052878u, page, 0x41u, 0, 0);
    call_vtable(cpu, item41, 0x10u, 0, 0);
    call_vtable(cpu, item41, 0x18u, 0, 0);

    uint32_t item42 = call_guest(cpu, 0x10052878u, page, 0x42u, 0, 0);
    mem_w8(item42 + 0x128u, 1u);
    call_vtable(cpu, item42, 0x10u, 0, 0);
    call_vtable(cpu, item42, 0x14u, 0, 0);

    uint32_t item40 = call_guest(cpu, 0x10052878u, page, 0x40u, 0, 0);
    call_guest(cpu, 0x1004B83Cu, item40, 0, 0, 0); /* clear device list */

    uint32_t cur_page = call_guest(cpu, 0x100507B4u, menu, 0, 0, 0);
    if (cur_page == 0u || mem_r32(cur_page + 0x1Cu) != 0x40Bu) {
        call_guest(cpu, 0x100500B8u, menu, page, 1u, 0);
        call_guest(cpu, 0x10050734u, menu, item40, 0, 0);
    }
    mp_set_comms_state(cpu, eng, 0x10u, 1u);
}

bool decomp_engine_mp_start_discovery(Cpu *cpu) {
    mp_start_discovery(cpu, cpu->r[0], cpu->r[1]);
    return true;
}

static void mp_stop_discovery(Cpu *cpu, uint32_t eng) {
    mp_trace_log(eng, 900u);
    uint32_t disc = mem_r32(eng + 0x340u);
    if (disc) {
        call_guest(cpu, IMP_GCX_DISC_CANCEL, disc, 0, 0, 0);
        delete_virtual_obj(cpu, mem_r32(eng + 0x340u));
        mem_w32(eng + 0x340u, 0u);
    }
    if (mem_r32(eng + 0x314u) == 0x10u) {
        mp_set_comms_state(cpu, eng, 0u, 0u);
    }
    mem_w8(eng + 0x320u, 0u);

    uint32_t menu = mem_r32(eng + ENG_OFF_MENU_MGR);
    uint32_t page = call_guest(cpu, 0x100501E8u, menu, 0x40Bu, 0, 0);
    if (page) {
        uint32_t item41 = call_guest(cpu, 0x10052878u, page, 0x41u, 0, 0);
        call_vtable(cpu, item41, 0x0Cu, 0, 0);
        call_vtable(cpu, item41, 0x14u, 0, 0);

        uint32_t item42 = call_guest(cpu, 0x10052878u, page, 0x42u, 0, 0);
        call_vtable(cpu, item42, 0x10u, 0, 0);
        call_vtable(cpu, item42, 0x18u, 0, 0);
    }
}

bool decomp_engine_mp_stop_discovery(Cpu *cpu) {
    mp_stop_discovery(cpu, cpu->r[0]);
    return true;
}

/* ============================================================================
 * 0x1000E2A8: mp_pause(broadcast)
 * ============================================================================ */
static void mp_pause(Cpu *cpu, uint32_t eng, uint32_t broadcast) {
    uint32_t bt = mem_r32(eng + 0x33Cu);
    if (!bt) return;

    mp_trace_log(eng, 1000u);
    mp_set_comms_state(cpu, eng, 0u, 1u);

    int32_t role = (int32_t)call_guest(cpu, IMP_GC2_CONNECTION_ROLE, bt, 0, 0, 0);
    if (role == 0) {
        mp_trace_log(eng, 1001u);
        return;
    }

    uint32_t menu = mem_r32(eng + ENG_OFF_MENU_MGR);
    if (role == 1) {
        mp_trace_log(eng, 1002u);
        if (mem_r8(eng + 0x1724u) == 0u) {
            mem_w8(eng + 0x1724u, 1u);
            mp_trace_log(eng, 1012u);
            call_guest(cpu, 0x100212A4u, eng, 1u, 0, 0); /* open_pause_menu */
        } else {
            uint8_t on_pause = (uint8_t)(call_guest(cpu, 0x1005057Cu, menu, 0x45Cu, 0, 0) & 0xFFu);
            uint8_t on_wait = on_pause
                ? (uint8_t)(call_guest(cpu, 0x10050638u, menu, 0x3F5u, 0, 0) & 0xFFu)
                : 0u;
            if (!on_pause || on_wait) {
                mp_menu_clear_and_push(cpu, eng, 0x45Cu);
            }
        }
        if (broadcast != 0u) {
            mp_trace_log(eng, 1022u);
            mem_w8(eng + 0x32Cu, mem_r8(eng + 0x17A4u));
            mp_set_comms_state(cpu, eng, 8u, 1u);
        }
    } else if (role == 2) {
        mp_trace_log(eng, 1003u);
        if (mem_r8(eng + 0x1724u) == 0u) {
            mem_w8(eng + 0x1724u, 1u);
            call_guest(cpu, 0x100212A4u, eng, 1u, 0, 0);
        } else {
            uint8_t on_pause = (uint8_t)(call_guest(cpu, 0x1005057Cu, menu, 0x45Cu, 0, 0) & 0xFFu);
            uint8_t on_wait = on_pause
                ? (uint8_t)(call_guest(cpu, 0x10050638u, menu, 0x3F5u, 0, 0) & 0xFFu)
                : 0u;
            if (!on_pause || on_wait) {
                mp_menu_clear_and_push(cpu, eng, 0x45Cu);
            }
        }
        mp_set_comms_state(cpu, eng, 8u, 1u);
    }
}

bool decomp_engine_mp_pause(Cpu *cpu) {
    mp_pause(cpu, cpu->r[0], cpu->r[1]);
    return true;
}

/* ============================================================================
 * 0x1000E4C4: Drop single client slot
 * ============================================================================ */
static void mp_drop_client_slot(Cpu *cpu, uint32_t eng, uint32_t slot) {
    if (slot < 4u) {
        s_mp_host_buf.valid[slot]   = 0u;
        s_mp_host_buf.sent[slot]    = 0u;
        s_mp_host_buf.latest[slot]  = 0u;
        s_mp_host_buf.latched[slot] = 0u;
        s_mp_host_buf.fell[slot]    = 0u;
        s_mp_host_buf.repress[slot] = 0u;
    }
    uint32_t cid = mem_r32(eng + 0x16BCu + slot * 4u);
    call_guest(cpu, IMP_GC2_DISCONNECT_CLIENT, mem_r32(eng + 0x33Cu), cid, 1u, 0);
    mem_w32(eng + 0x1698u + slot * 4u, 0u);
    mem_w32(eng + 0x16A8u + slot * 4u, 0u);
    mem_w32(eng + 0x1840u + slot * 4u, 0u);
    mem_w32(eng + 0x16BCu + slot * 4u, 0xFFu);
    mem_w32(eng + 0x16CCu + cid * 4u, 0xFFu);
    mem_w32(eng + 0x16F0u + slot * 4u, 0u);
    mem_w32(eng + 0x16DCu + slot * 4u, 0u);
}

bool decomp_engine_mp_drop_client_slot(Cpu *cpu) {
    mp_drop_client_slot(cpu, cpu->r[0], cpu->r[1]);
    return true;
}

/* ============================================================================
 * 0x1000E544: DisconnectAll
 * ============================================================================ */
static void mp_disconnect_all(Cpu *cpu, uint32_t eng) {
    uint32_t disc = mem_r32(eng + 0x340u);
    if (disc) {
        call_guest(cpu, IMP_GCX_DISC_CANCEL, disc, 0, 0, 0);
        delete_virtual_obj(cpu, mem_r32(eng + 0x340u));
        mem_w32(eng + 0x340u, 0u);
    }

    uint32_t bt = mem_r32(eng + 0x33Cu);
    if (!bt) return;

    mp_trace_log(eng, 1100u);
    int32_t role = (int32_t)call_guest(cpu, IMP_GC2_CONNECTION_ROLE, bt, 0, 0, 0);
    if (role == 2) {
        for (uint32_t i = 1u; i <= 3u; i++) {
            if (mem_r32(eng + 0x16A8u + i * 4u) == 2u) {
                uint32_t cid = mem_r32(eng + 0x16BCu + i * 4u);
                if (cid != 0xFFu) {
                    call_guest(cpu, IMP_GC2_DISCONNECT_CLIENT,
                               mem_r32(eng + 0x33Cu), cid, 1u, 0);
                }
            }
        }
    } else if ((int32_t)call_guest(cpu, IMP_GC2_CONNECTION_ROLE,
                                   mem_r32(eng + 0x33Cu), 0, 0, 0) == 1) {
        if ((int32_t)call_guest(cpu, IMP_GC2_CONNECT_STATE,
                                mem_r32(eng + 0x33Cu), 0, 0, 0) == 2) {
            call_guest(cpu, IMP_GC2_DISCONNECT, mem_r32(eng + 0x33Cu), 0, 0, 0);
        }
    }

    delete_virtual_obj(cpu, mem_r32(eng + 0x33Cu));
    mem_w32(eng + 0x33Cu, 0u);
    mp_set_comms_state(cpu, eng, 0u, 0u);
}

bool decomp_engine_mp_disconnect_all(Cpu *cpu) {
    mp_disconnect_all(cpu, cpu->r[0]);
    return true;
}

/* ============================================================================
 * 0x1000E650 / 0x1000E6E0 / 0x1000E6E4: Fatal comms error & timeout
 * ============================================================================ */
static void mp_fatal_error(Cpu *cpu, uint32_t eng) {
    uint32_t bt = mem_r32(eng + 0x33Cu);
    if (bt) call_guest(cpu, IMP_GC2_DISCONNECT, bt, 0, 0, 0);

    engine_stop_all_audio(eng);
    mp_set_comms_state(cpu, eng, 0u, 0u);
    delete_virtual_obj(cpu, mem_r32(eng + 0x33Cu));
    mem_w32(eng + 0x33Cu, 0u);

    mp_menu_clear_and_push(cpu, eng, 0x45Fu);
}

bool decomp_engine_mp_fatal_error(Cpu *cpu) {
    mp_fatal_error(cpu, cpu->r[0]);
    return true;
}

bool decomp_engine_mp_fatal_error_str(Cpu *cpu) {
    mp_fatal_error(cpu, cpu->r[0]);
    return true;
}

bool decomp_engine_mp_timed_out(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    mp_trace_log(eng, 9999u);
    mp_fatal_error(cpu, eng);
    return true;
}

/* ============================================================================
 * 0x1000E718: mp_endGame (host broadcasts 2-byte msg 8 and enters state 0x11)
 * ============================================================================ */
bool decomp_engine_mp_end_game_host(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    int32_t role = (int32_t)call_guest(cpu, IMP_GC2_CONNECTION_ROLE,
                                       mem_r32(eng + 0x33Cu), 0, 0, 0);
    if (role != 2) return true;

    mp_trace_log(eng, 1200u);

    uint32_t saved_sp = cpu->r[13];
    uint32_t pkt_va = saved_sp - 2u;
    uint32_t des_va = saved_sp - 12u;
    cpu->r[13] = des_va;
    mem_w16(pkt_va, 8u);
    call_guest(cpu, IMP_TPTRC8_CTOR, des_va, pkt_va, 2u, 0);

    for (uint32_t i = 1u; i <= 3u; i++) {
        uint32_t cid = mem_r32(eng + 0x16BCu + i * 4u);
        if (cid != 0xFFu) {
            int32_t err = (int32_t)call_guest(cpu, IMP_GC2_SEND_DATA_TO,
                                              mem_r32(eng + 0x33Cu), cid, des_va, 0);
            if (err != 0) {
                mp_fatal_error(cpu, eng);
                mp_trace_log(eng, 1299u);
            }
        }
    }
    cpu->r[13] = saved_sp;

    mp_set_comms_state(cpu, eng, 0u, 0u);
    engine_set_state(cpu, eng, 0x11);
    return true;
}

/* ============================================================================
 * 0x1000E7E0 / 0x1000E7FC: Re-enter lobby / Request endgame
 * ============================================================================ */
bool decomp_engine_mp_reenter_lobby(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    if (mem_r8(eng + 0x338u) != 0u) {
        mp_open_host_lobby(cpu, eng);
    } else {
        mp_join_game(cpu, eng, 0u);
    }
    return true;
}

bool decomp_engine_mp_request_endgame(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    mem_w8(eng + 0x32Du, mem_r8(eng + 0x17A4u));
    mp_set_comms_state(cpu, eng, 9u, 1u);
    return true;
}

/* ============================================================================
 * 0x1000E820: mp_continueGame
 * ============================================================================ */
static void mp_continue_game(Cpu *cpu, uint32_t eng) {
    uint32_t menu = mem_r32(eng + ENG_OFF_MENU_MGR);
    if ((call_guest(cpu, 0x100507CCu, menu, 0, 0, 0) & 0xFFu) != 0u) return;

    mp_trace_log(eng, 1300u);
    int32_t role = (int32_t)call_guest(cpu, IMP_GC2_CONNECTION_ROLE,
                                       mem_r32(eng + 0x33Cu), 0, 0, 0);
    if (role == 0) {
        mp_trace_log(eng, 1301u);
        return;
    }

    uint32_t saved_sp = cpu->r[13];
    uint32_t pkt_va = saved_sp - 8u;
    uint32_t des_va = saved_sp - 16u;
    cpu->r[13] = des_va;

    if (role == 1) {
        mp_trace_log(eng, 1302u);
        mem_w8(pkt_va + 0u, 5u);
        for (uint32_t i = 1u; i < 8u; i++) mem_w8(pkt_va + i, 0u);
        call_guest(cpu, IMP_TPTRC8_CTOR, des_va, pkt_va, 8u, 0);
        int32_t err = (int32_t)call_guest(cpu, IMP_GC2_SEND_DATA,
                                          mem_r32(eng + 0x33Cu), des_va, 0, 0);
        if (err != 0) {
            mp_trace_log(eng, 1398u);
            mp_fatal_error(cpu, eng);
        }
    } else if (role == 2) {
        mp_trace_log(eng, 1303u);
        if (mem_r32(eng + 0x314u) != 0x0Du) {
            for (uint32_t i = 0u; i <= 3u; i++) mem_w8(eng + 0x16B8u + i, 0u);
            mp_menu_clear_and_push(cpu, eng, 0x3F5u);
            mp_set_comms_state(cpu, eng, 0x0Du, 1u);
        }

        mem_w8(pkt_va + 0u, 5u);
        for (uint32_t i = 1u; i < 8u; i++) mem_w8(pkt_va + i, 0u);
        uint32_t t = mem_r32(eng + 0x18B90u);
        mem_w8(pkt_va + 1u, (uint8_t)(t & 0xFFu));
        mem_w8(pkt_va + 2u, (uint8_t)((t >> 8) & 0xFFu));
        mem_w8(pkt_va + 3u, (uint8_t)((t >> 16) & 0xFFu));
        mem_w8(pkt_va + 4u, (uint8_t)((t >> 24) & 0xFFu));

        call_guest(cpu, IMP_TPTRC8_CTOR, des_va, pkt_va, 8u, 0);
        for (uint32_t i = 1u; i <= 3u; i++) {
            uint32_t cid = mem_r32(eng + 0x16BCu + i * 4u);
            if (cid != 0xFFu) {
                int32_t err = (int32_t)call_guest(cpu, IMP_GC2_SEND_DATA_TO,
                                                  mem_r32(eng + 0x33Cu), cid, des_va, 0);
                if (err != 0) mp_fatal_error(cpu, eng);
            }
        }
    }
    cpu->r[13] = saved_sp;
}

bool decomp_engine_mp_continue_game(Cpu *cpu) {
    mp_continue_game(cpu, cpu->r[0]);
    return true;
}

/* ============================================================================
 * 0x1000EA3C / 0x1000EBA0 / 0x1000EBCC: mp_sendParms / mp_welcomeAll / mp_welcome
 * ============================================================================ */
static void mp_send_parms(Cpu *cpu, uint32_t eng, uint32_t target_slot) {
    if ((int32_t)call_guest(cpu, IMP_GC2_CONNECTION_ROLE,
                            mem_r32(eng + 0x33Cu), 0, 0, 0) != 2) return;

    mem_w32(eng + 0x1840u + target_slot * 4u, 2u);
    mp_trace_log(eng, 1400u);

    mem_w32(eng + 0x17B4u, mem_r32(eng + 0x1D10u));
    mem_w32(eng + 0x17B8u, mem_r32(eng + 0x1D14u));
    mp_welcome_all(cpu, eng);

    uint32_t saved_sp = cpu->r[13];
    uint32_t frame = saved_sp - 0x638u;
    cpu->r[13] = frame;

    uint32_t des_va = frame + 0x08u;
    uint32_t payload_va = frame + 0x10u; /* 1B idx + 3B pad + TBuf16<256> at +0x14 */
    uint32_t pkt_va = frame + 0x21Cu;    /* 2B msg_type(4) + 0x20C payload */

    call_guest(cpu, IMP_TBUFBASE16_CTOR, payload_va + 4u, 0x100u, 0, 0);

    for (uint32_t p = 0u; p <= 3u; p++) {
        mem_w8(payload_va, (uint8_t)p);
        uint32_t name_des = eng + 0xE00u + p * 0x230u;
        uint32_t ptrz = call_guest(cpu, IMP_TDES16_PTRZ, name_des, 0, 0, 0);
        call_guest(cpu, IMP_TDES16_COPY_CSTR, payload_va + 4u, ptrz, 0, 0);

        mem_w16(pkt_va, 4u);
        call_guest(cpu, IMP_MEM_COPY, pkt_va + 2u, payload_va, 0x20Cu, 0);
        call_guest(cpu, IMP_TPTRC8_CTOR, des_va, pkt_va, 0x838u, 0);

        uint32_t cid = mem_r32(eng + 0x16BCu + target_slot * 4u);
        int32_t err = (int32_t)call_guest(cpu, IMP_GC2_SEND_DATA_TO,
                                          mem_r32(eng + 0x33Cu), cid, des_va, 0);
        if (err != 0) {
            mp_trace_log(eng, 6099u);
            mp_fatal_error(cpu, eng);
            break;
        }
    }
    cpu->r[13] = saved_sp;
}

bool decomp_engine_mp_send_parms(Cpu *cpu) {
    mp_send_parms(cpu, cpu->r[0], cpu->r[1]);
    return true;
}

static void mp_welcome_all(Cpu *cpu, uint32_t eng) {
    for (uint32_t i = 1u; i <= 3u; i++) {
        mp_welcome_client(cpu, eng, i);
    }
}

bool decomp_engine_mp_welcome_all(Cpu *cpu) {
    mp_welcome_all(cpu, cpu->r[0]);
    return true;
}

static void mp_welcome_client(Cpu *cpu, uint32_t eng, uint32_t slot) {
    if (mem_r32(eng + 0x16A8u + slot * 4u) != 2u) return;

    mp_trace_log(eng, 6000u);

    uint32_t saved_sp = cpu->r[13];
    uint32_t frame = saved_sp - 0x3B4u;
    cpu->r[13] = frame;

    uint32_t des_va = frame;
    uint32_t parms_va = frame + 0x08u;
    uint32_t pkt_va = frame + 0x140u;

    call_guest(cpu, IMP_MEMCPY, parms_va, eng + 0x17ACu, 0x138u, 0);
    mem_w32(eng + 0x18E0u, mem_r32(eng + 0x18B90u));
    mem_w16(pkt_va, 0u);
    call_guest(cpu, IMP_TPTRC8_CTOR, des_va, pkt_va, 0x4E8u, 0);

    if (mem_r32(eng + 0x16A8u + slot * 4u) == 2u) {
        mem_w8(parms_va + 1u, (uint8_t)slot);
        call_guest(cpu, IMP_MEM_COPY, pkt_va + 2u, parms_va, 0x138u, 0);
        uint32_t cid = mem_r32(eng + 0x16BCu + slot * 4u);
        int32_t err = (int32_t)call_guest(cpu, IMP_GC2_SEND_DATA_TO,
                                          mem_r32(eng + 0x33Cu), cid, des_va, 0);
        if (err != 0) {
            mp_trace_log(eng, 1498u);
            mp_fatal_error(cpu, eng);
        }
    }
    cpu->r[13] = saved_sp;
}

bool decomp_engine_mp_welcome_client(Cpu *cpu) {
    mp_welcome_client(cpu, cpu->r[0], cpu->r[1]);
    return true;
}

/* ============================================================================
 * 0x1000ECDC: mp_startGame
 * ============================================================================ */
static void mp_start_game(Cpu *cpu, uint32_t eng) {
    call_guest(cpu, 0x100503D0u, mem_r32(eng + ENG_OFF_MENU_MGR), 0u, 0, 0);
    mp_trace_log(eng, 1500u);
    mp_set_comms_state(cpu, eng, 7u, 1u);

    for (uint32_t i = 0u; i < 4u; i++) mem_w8(eng + 0x1D63u + i, 0u);
    for (uint32_t i = 0u; i < 16u; i++) mem_w8(eng + 0x170Cu + i, 0u);
    engine_mp_reset_input_state();

    int32_t role = (int32_t)call_guest(cpu, IMP_GC2_CONNECTION_ROLE,
                                       mem_r32(eng + 0x33Cu), 0, 0, 0);
    if (role == 1) return;
    if (role == 0) {
        mp_trace_log(eng, 1501u);
        return;
    }
    if (role != 2) {
        mp_trace_log(eng, 1504u);
        return;
    }

    mp_trace_log(eng, 1503u);
    uint32_t saved_sp = cpu->r[13];
    uint32_t pkt_va = saved_sp - 4u;
    uint32_t des_va = saved_sp - 12u;
    cpu->r[13] = des_va;

    mem_w8(pkt_va + 0u, 1u);
    mem_w8(pkt_va + 1u, (uint8_t)mp_xor_checksum(eng + 0x1D08u));
    call_guest(cpu, IMP_TPTRC8_CTOR, des_va, pkt_va, 2u, 0);

    for (uint32_t i = 1u; i <= 3u; i++) {
        uint32_t cid = mem_r32(eng + 0x16BCu + i * 4u);
        if (cid != 0xFFu) {
            int32_t err = (int32_t)call_guest(cpu, IMP_GC2_SEND_DATA_TO,
                                              mem_r32(eng + 0x33Cu), cid, des_va, 0);
            if (err != 0) mp_fatal_error(cpu, eng);
        }
    }
    cpu->r[13] = saved_sp;
}

bool decomp_engine_mp_start_game(Cpu *cpu) {
    mp_start_game(cpu, cpu->r[0]);
    return true;
}

/* ============================================================================
 * 0x1000EE14: ApplyPlayerKeyMask(player_idx, new_mask)
 * Diffs each of 8 action bits against prev mask at eng+0x1D63[player] and
 * calls CSnake::SetKeyAction (0x1008264C) for every changed bit.
 * ============================================================================ */
static void mp_apply_player_keys(Cpu *cpu, uint32_t eng, uint32_t player_idx, uint32_t key_mask) {
    player_idx &= 0xFFu;
    key_mask &= 0xFFu;
    uint32_t snake = mem_r32(eng + 0x18F4u + player_idx * 4u);
    if (!snake) return;

    uint32_t prev_mask = mem_r8(eng + 0x1D63u + player_idx);
    for (uint32_t bit = 0u; bit <= 7u; bit++) {
        uint32_t old_b = (prev_mask >> bit) & 1u;
        uint32_t new_b = (key_mask >> bit) & 1u;
        if (old_b != new_b) {
            uint32_t cur_snake = mem_r32(eng + 0x18F4u + player_idx * 4u);
            call_guest(cpu, 0x1008264Cu, cur_snake, bit, new_b, 0);
        }
    }
    mem_w8(eng + 0x1D63u + player_idx, (uint8_t)key_mask);
}

bool decomp_engine_mp_apply_player_keys(Cpu *cpu) {
    mp_apply_player_keys(cpu, cpu->r[0], cpu->r[1], cpu->r[2]);
    return true;
}

/* ============================================================================
 * 0x1000EEA0 / 0x1000EEF8: mp_AcceptPlayer / mp_KickPlayer
 * ============================================================================ */
bool decomp_engine_mp_accept_player(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    uint32_t slot = cpu->r[1];
    uint32_t slot_state = cpu->r[2];
    mem_w32(eng + 0x1840u + slot * 4u, slot_state);
    uint32_t addr_des = eng + 0xDD8u + slot * 0x230u;
    int32_t err = (int32_t)call_guest(cpu, IMP_GC2_DECLARE_REMOTE_DEV,
                                      mem_r32(eng + 0x33Cu), addr_des, 0, 0);
    if (err != 0) mp_fatal_error(cpu, eng);
    return true;
}

bool decomp_engine_mp_kick_player(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    uint32_t slot = cpu->r[1];
    mem_w32(eng + 0x1840u + slot * 4u, 9u);
    uint32_t cid = mem_r32(eng + 0x16BCu + slot * 4u);
    cpu->r[0] = call_guest(cpu, IMP_GC2_CONNECT_CLIENT, mem_r32(eng + 0x33Cu), cid, 0, 0);
    return true;
}

/* ============================================================================
 * 0x1000EF1C: MGameCommsObserver::OnClientRequest(dev_info)
 * ============================================================================ */
static void mp_on_client_request(Cpu *cpu, uint32_t eng, uint32_t dev_info_va) {
    if (mem_r32(eng + 0x33Cu) == 0u) return;
    mp_trace_log(eng, 2100u);

    for (uint32_t i = 1u; i <= 3u; i++) {
        if (mem_r32(eng + 0x1840u + i * 4u) == 2u) {
            uint32_t addr_des = eng + 0xDD8u + i * 0x230u;
            if ((int32_t)call_guest(cpu, IMP_TDESC8_COMPARE, addr_des, dev_info_va, 0, 0) == 0) {
                mem_w32(eng + 0x1840u + i * 4u, 6u);
                mem_w32(eng + 0x1698u + i * 4u, 1u);
                mp_set_comms_state(cpu, eng, 0x13u, 1u);
                return;
            }
        }
    }

    uint32_t free_slot = 4u;
    for (uint32_t i = 1u; i <= 3u; i++) {
        if (mem_r32(eng + 0x1840u + i * 4u) == 0u) {
            free_slot = i;
            break;
        }
    }
    if (free_slot <= 3u) {
        uint32_t slot_base = eng + 0xDD8u + free_slot * 0x230u;
        call_guest(cpu, IMP_TDES8_COPY_DES, slot_base, dev_info_va, 0, 0);
        call_guest(cpu, IMP_TDES16_COPY_DES, slot_base + 0x28u, dev_info_va + 0x28u, 0, 0);
        mem_w32(eng + 0x1840u + free_slot * 4u, 5u);
        mem_w32(eng + 0x16DCu + free_slot * 4u,
                call_guest(cpu, IMP_USER_TICK_COUNT, 0, 0, 0, 0));
    }
    call_guest(cpu, 0x10050364u, mem_r32(eng + ENG_OFF_MENU_MGR), 0, 0, 0);
}

bool decomp_engine_mp_on_client_request(Cpu *cpu) {
    mp_on_client_request(cpu, cpu->r[0], cpu->r[1]);
    return true;
}

/* ============================================================================
 * 0x1000F04C: MGameCommsObserver::OnDeclared(conn_id, dev_info, err)
 * ============================================================================ */
static void mp_on_declared(Cpu *cpu, uint32_t eng, int32_t conn_id,
                           uint32_t dev_info_va, int32_t err) {
    uint32_t bt = mem_r32(eng + 0x33Cu);
    if (!bt) return;
    mp_trace_log(eng, 2200u);

    int32_t role = (int32_t)call_guest(cpu, IMP_GC2_CONNECTION_ROLE, bt, 0, 0, 0);
    if (role == 0) {
        mp_trace_log(eng, 2201u);
        return;
    }

    if (role == 1) {
        if (err == 0) {
            mp_set_comms_state(cpu, eng, 2u, 1u);
            mp_trace_log(eng, 2202u);
            mp_menu_clear_and_push(cpu, eng, 0x3F2u);
        } else {
            mp_trace_log(eng, 2292u);
            mp_fatal_error(cpu, eng);
        }
    } else if (role == 2) {
        if (err == 0) {
            uint32_t slot = 1u;
            for (; slot <= 3u; slot++) {
                if (mem_r32(eng + 0x1698u + slot * 4u) == 0u) {
                    uint32_t st = mem_r32(eng + 0x1840u + slot * 4u);
                    if (st >= 6u && st <= 8u) break;
                }
            }
            if (slot == 4u) return;

            mem_w32(eng + 0x16BCu + slot * 4u, (uint32_t)conn_id);
            mem_w32(eng + 0x16CCu + (uint32_t)conn_id * 4u, slot);

            uint32_t slot_base = eng + 0xDD8u + slot * 0x230u;
            call_guest(cpu, IMP_TDES8_COPY_DES, slot_base, dev_info_va, 0, 0);
            call_guest(cpu, IMP_TDES16_COPY_DES, slot_base + 0x28u, dev_info_va + 0x28u, 0, 0);

            mem_w32(eng + 0x1698u + slot * 4u, 1u);
            mp_trace_log(eng, 2203u);
            mp_set_comms_state(cpu, eng, 0x13u, 1u);

            uint32_t pid = mem_r32(eng + 0x17A4u);
            uint32_t snake = mem_r32(eng + 0x18F4u + pid * 4u);
            mem_w8(snake + 0xC5Cu, (uint8_t)pid);
        } else {
            mp_trace_log(eng, 2293u);
            if (conn_id >= 0) {
                mp_fatal_error(cpu, eng);
            }
        }
    }
}

bool decomp_engine_mp_on_declared(Cpu *cpu) {
    mp_on_declared(cpu, cpu->r[0], (int32_t)cpu->r[1], cpu->r[2], (int32_t)cpu->r[3]);
    return true;
}

/* ============================================================================
 * 0x1000F3A4: MGameCommsObserver::OnClientConnected(conn_id, err)
 * ============================================================================ */
static void mp_on_client_connected(Cpu *cpu, uint32_t eng, uint32_t conn_id, int32_t err) {
    uint32_t bt = mem_r32(eng + 0x33Cu);
    if (!bt) return;
    mp_trace_log(eng, 2300u);

    int32_t role = (int32_t)call_guest(cpu, IMP_GC2_CONNECTION_ROLE, bt, 0, 0, 0);
    if (role == 0) {
        mp_trace_log(eng, 2301u);
        return;
    }

    if (role == 1) {
        if (err == 0) {
            mp_trace_log(eng, 2302u);
            mp_menu_clear_and_push(cpu, eng, 0x3F6u);
        } else {
            mp_trace_log(eng, 2392u);
            mp_fatal_error(cpu, eng);
        }
    } else if (role == 2) {
        if (err == 0) {
            uint32_t slot = mem_r32(eng + 0x16CCu + conn_id * 4u);
            if (slot == 0xFFu) {
                mp_fatal_error(cpu, eng);
                return;
            }
            if (mem_r32(eng + 0x1698u + slot * 4u) == 5u) {
                mp_trace_log(eng, 2304u);
                mem_w32(eng + 0x1698u + slot * 4u, 2u);
                uint32_t next_st = (mem_r32(eng + 0x1840u + slot * 4u) == 9u) ? 0x16u : 3u;
                mp_set_comms_state(cpu, eng, next_st, 1u);
            } else {
                mp_trace_log(eng, 2303u);
                mem_w32(eng + 0x1698u + slot * 4u, 2u);
                uint32_t st = mem_r32(eng + 0x1840u + slot * 4u);
                uint32_t next_st = (st == 6u) ? 0x14u : ((st == 8u) ? 0x17u : 0x15u);
                mp_set_comms_state(cpu, eng, next_st, 1u);
            }
        } else {
            uint32_t slot = mem_r32(eng + 0x16CCu + conn_id * 4u);
            uint32_t menu = mem_r32(eng + ENG_OFF_MENU_MGR);
            uint8_t on_lobby = (uint8_t)(call_guest(cpu, 0x10050638u, menu, 0x40Du, 0, 0) & 0xFFu);
            uint32_t cst = mem_r32(eng + 0x1698u + slot * 4u);
            if (on_lobby && (cst == 1u || cst == 5u)) {
                mp_trace_log(eng, 2399u);
                mp_drop_client_slot(cpu, eng, slot);
                mp_set_comms_state(cpu, eng, 0x12u, 1u);
                mp_menu_push_page(cpu, eng, 0x460u);
            } else {
                mp_trace_log(eng, 2398u);
                mp_fatal_error(cpu, eng);
            }
        }
    }
}

bool decomp_engine_mp_on_client_connected(Cpu *cpu) {
    mp_on_client_connected(cpu, cpu->r[0], cpu->r[1], (int32_t)cpu->r[2]);
    return true;
}

/* ============================================================================
 * 0x1000F600: MGameCommsObserver::OnDisconnect(conn_id, err)
 * ============================================================================ */
static void mp_on_disconnect(Cpu *cpu, uint32_t eng, uint32_t conn_id, int32_t err) {
    mp_trace_log(eng, 2400u);
    uint32_t bt = mem_r32(eng + 0x33Cu);
    if (!bt) return;
    if (mem_r8(eng + 0x322u) != 0u) return;
    if (mem_r32(eng + ENG_OFF_STATE) == 0x11u) return;

    if (err == -36) { /* KErrDisconnected */
        mp_trace_log(eng, 2401u);
        if (mem_r8(eng + 0x318u) != 0u) {
            uint32_t slot = mem_r32(eng + 0x16CCu + conn_id * 4u);
            uint32_t menu = mem_r32(eng + ENG_OFF_MENU_MGR);
            uint8_t on_lobby = (uint8_t)(call_guest(cpu, 0x10050638u, menu, 0x40Du, 0, 0) & 0xFFu);
            uint32_t cst = mem_r32(eng + 0x1698u + slot * 4u);
            if (on_lobby && (cst == 1u || cst == 5u)) {
                mp_trace_log(eng, 2498u);
                mp_drop_client_slot(cpu, eng, slot);
                mp_set_comms_state(cpu, eng, 0x12u, 1u);
                mp_menu_push_page(cpu, eng, 0x460u);
            } else {
                mp_trace_log(eng, 2499u);
                mp_fatal_error(cpu, eng);
            }
        } else {
            int32_t role = (int32_t)call_guest(cpu, IMP_GC2_CONNECTION_ROLE, bt, 0, 0, 0);
            if (role == 1 && mem_r8(eng + 0x319u) != 0u) {
                mp_trace_log(eng, 2402u);
                mp_set_comms_state(cpu, eng, 2u, 1u);
            }
        }
    } else if (err == 0) {
        int32_t role = (int32_t)call_guest(cpu, IMP_GC2_CONNECTION_ROLE, bt, 0, 0, 0);
        if (role == 2) {
            mp_trace_log(eng, 2403u);
            mp_set_comms_state(cpu, eng, 0x11u, 1u);
            uint32_t cid = mem_r32(eng + 0x16BCu + conn_id * 4u);
            if (cid != 0xFFu) {
                mem_w32(eng + 0x1698u + cid * 4u, 5u);
            }
        }
    }
}

bool decomp_engine_mp_on_disconnect(Cpu *cpu) {
    mp_on_disconnect(cpu, cpu->r[0], cpu->r[1], (int32_t)cpu->r[2]);
    return true;
}

/* ============================================================================
 * 0x1000F7D8: MGameCommsObserver::OnReceiveData(conn_id, des8)
 * ============================================================================ */
static uint8_t des8_at(Cpu *cpu, uint32_t des_va, uint32_t idx) {
    uint32_t ptr = call_guest(cpu, IMP_TDESC8_ATC, des_va, idx, 0, 0);
    return mem_r8(ptr);
}

static void mp_on_receive_data(Cpu *cpu, uint32_t eng, uint32_t conn_id, uint32_t des_va) {
    uint32_t bt = mem_r32(eng + 0x33Cu);
    if (!bt) return;

    int32_t role = (int32_t)call_guest(cpu, IMP_GC2_CONNECTION_ROLE, bt, 0, 0, 0);
    if (role == 0) {
        mp_trace_log(eng, 2501u);
        return;
    }

    uint32_t menu = mem_r32(eng + ENG_OFF_MENU_MGR);
    uint8_t msg = des8_at(cpu, des_va, 0u);

    if (role == 1) {
        switch (msg) {
        case 0: { /* Welcome / GameParms */
            mp_trace_log(eng, 2503u);
            uint32_t saved_sp = cpu->r[13];
            uint32_t tmp_va = saved_sp - 0x138u;
            cpu->r[13] = tmp_va;
            uint32_t src = call_guest(cpu, IMP_TDESC8_PTR, des_va, 0, 0, 0) + 2u;
            call_guest(cpu, IMP_MEM_COPY, tmp_va, src, 0x138u, 0);
            call_guest(cpu, IMP_MEMCPY, eng + 0x17ACu, tmp_va, 0x138u, 0);

            mem_w32(eng + 0x17A4u, mem_r8(eng + 0x17ADu));
            /* Set RNG seed (0x100954B0) from eng+0x17B4 */
            mem_w32(eng + 0x1D00u, mem_r32(eng + 0x17B4u));
            mem_w32(eng + 0x1D04u, mem_r32(eng + 0x17B8u));
            mem_w32(eng + 0x1D10u, mem_r32(tmp_va + 8u));
            mem_w32(eng + 0x1D14u, mem_r32(tmp_va + 12u));
            mem_w32(eng + 0x18B90u, mem_r32(tmp_va + 0x134u));
            cpu->r[13] = saved_sp;

            uint32_t cur_page = call_guest(cpu, 0x100507B4u, menu, 0, 0, 0);
            if (mem_r32(cur_page + 0x1Cu) != 0x40Eu) {
                mp_menu_clear_and_push(cpu, eng, 0x40Eu);
            } else {
                call_guest(cpu, 0x10050364u, menu, 0, 0, 0);
            }
            break;
        }
        case 1: /* StartGame */
            mp_trace_log(eng, 2504u);
            mp_start_game(cpu, eng);
            break;

        case 3: { /* Pause */
            mp_trace_log(eng, 2505u);
            mem_w8(eng + 0x32Cu, des8_at(cpu, des_va, 1u));
            if (mem_r8(eng + 0x1724u) == 0u || mem_r32(eng + 0x314u) == 0x0Bu) {
                mp_pause(cpu, eng, 0u);
            } else {
                call_guest(cpu, 0x10050364u, menu, 0, 0, 0);
            }
            break;
        }
        case 4: { /* PlayerName */
            mp_trace_log(eng, 2508u);
            uint32_t saved_sp = cpu->r[13];
            uint32_t buf_va = saved_sp - 0x210u;
            cpu->r[13] = buf_va;
            uint32_t src = call_guest(cpu, IMP_TDESC8_PTR, des_va, 0, 0, 0) + 2u;
            call_guest(cpu, IMP_TBUFBASE16_CTOR, buf_va + 4u, 0x100u, 0, 0);
            call_guest(cpu, IMP_MEM_COPY, buf_va, src, 0x20Cu, 0);
            uint8_t idx = mem_r8(buf_va);
            call_guest(cpu, IMP_TDES16_COPY_DES, eng + 0xE00u + (uint32_t)idx * 0x230u,
                       buf_va + 4u, 0, 0);
            cpu->r[13] = saved_sp;
            call_guest(cpu, 0x10050364u, menu, 0, 0, 0);
            break;
        }
        case 5: { /* Continue */
            mp_trace_log(eng, 2550u);
            uint32_t t = (uint32_t)des8_at(cpu, des_va, 1u)
                       | ((uint32_t)des8_at(cpu, des_va, 2u) << 8)
                       | ((uint32_t)des8_at(cpu, des_va, 3u) << 16)
                       | ((uint32_t)des8_at(cpu, des_va, 4u) << 24);
            mem_w32(eng + 0x18B90u, t);

            if (mem_r32(eng + 0x314u) == 0x0Bu) {
                call_guest(cpu, 0x10039AECu, mem_r32(eng + ENG_OFF_COUNTDOWN_TIMER), t, 0, 0);
                mp_set_comms_state(cpu, eng, 0x0Eu, 1u);
            } else {
                uint32_t view = mem_r32(eng + ENG_OFF_VIEW);
                if (mem_r32(view + 0x4Cu) != 0u &&
                    (call_guest(cpu, 0x10050638u, menu, 0x45Cu, 0, 0) & 0xFFu) != 0u) {
                    mp_set_comms_state(cpu, eng, 0x0Au, 1u);
                } else {
                    mem_w8(eng + 0x32Cu, mem_r8(eng + 0x17A4u));
                    mp_pause(cpu, eng, 1u);
                    call_guest(cpu, 0x10050364u, menu, 0, 0, 0);
                }
            }
            break;
        }
        case 6: { /* EndGame notice */
            mp_trace_log(eng, 2507u);
            uint8_t who = des8_at(cpu, des_va, 1u);
            mem_w8(eng + 0x32Du, who);
            mem_w8(eng + 0x322u, 1u);
            mp_menu_push_page(cpu, eng, (who == 0u) ? 0x45Eu : 0x45Du);
            break;
        }
        case 7: { /* Tick input packet */
            mp_trace_log(eng, 2090u);
            uint8_t seq = des8_at(cpu, des_va, 1u);
            uint8_t wr = mem_r8(eng + 0x1819Du);
            mem_w8(eng + 0x1819Eu + wr, seq);

            if (mem_r8(eng + 0x1819Du) != des8_at(cpu, des_va, 1u)) {
                mp_trace_log(eng, 2091u);
                while (mem_r8(eng + 0x1819Du) != des8_at(cpu, des_va, 1u)) {
                    uint8_t cur_w = mem_r8(eng + 0x1819Du);
                    view_mp_client_on_tick_queued(cur_w);
                    mem_w32(eng + 0x186A0u + ((uint32_t)cur_w << 2), mem_r32(eng + 0x18B90u));
                    uint8_t s = des8_at(cpu, des_va, 1u);
                    cur_w = (uint8_t)(mem_r8(eng + 0x1819Du) + 1u);
                    mem_w8(eng + 0x1819Du, cur_w);
                    mem_w8(eng + 0x1819Eu + cur_w, s);
                }
            }

            uint8_t w = mem_r8(eng + 0x1819Du);
            uint32_t hoff = eng + 0x1829Eu + ((uint32_t)w << 2);
            mem_w8(hoff + 0u, des8_at(cpu, des_va, 2u));
            mem_w8(hoff + 1u, des8_at(cpu, des_va, 3u));
            mem_w8(hoff + 2u, des8_at(cpu, des_va, 4u));
            mem_w8(hoff + 3u, des8_at(cpu, des_va, 5u));

            uint8_t b9 = des8_at(cpu, des_va, 9u);
            uint8_t b8 = des8_at(cpu, des_va, 8u);
            uint8_t b7 = des8_at(cpu, des_va, 7u);
            uint8_t b6 = des8_at(cpu, des_va, 6u);
            uint32_t t = ((uint32_t)b9 << 24) | ((uint32_t)b8 << 16)
                       | ((uint32_t)b7 << 8) | (uint32_t)b6;
            uint8_t w2 = mem_r8(eng + 0x1819Du);
            view_mp_client_on_tick_queued(w2);
            mem_w32(eng + 0x186A0u + ((uint32_t)w2 << 2), t);
            mem_w8(eng + 0x1819Du, (uint8_t)(w2 + 1u));

            call_guest(cpu, 0x10024044u, mem_r32(eng + ENG_OFF_VIEW), 0, 0, 0);
            break;
        }
        case 8: /* EndGame results */
            mp_set_comms_state(cpu, eng, 0u, 1u);
            engine_set_state(cpu, eng, 0x11);
            mp_set_comms_state(cpu, eng, 0x0Fu, 1u);
            break;

        case 9: /* Accepted — waiting for host to start */
            mp_trace_log(eng, 2509u);
            call_guest(cpu, 0x1005021Cu, menu, 0u, 0, 0);
            mp_menu_push_page(cpu, eng, 0x45Au);
            mem_w32(eng + 0x16ECu, call_guest(cpu, IMP_USER_TICK_COUNT, 0, 0, 0, 0));
            mem_w8(eng + 0x318u, 0u);
            mem_w8(eng + 0x319u, 1u);
            break;

        case 13: /* Dropped back to lobby wait */
            mp_menu_clear_and_push(cpu, eng, 0x45Au);
            mem_w32(eng + 0x16ECu, call_guest(cpu, IMP_USER_TICK_COUNT, 0, 0, 0, 0));
            mem_w8(eng + 0x318u, 0u);
            mem_w8(eng + 0x319u, 1u);
            break;

        case 10: /* Rejected */
            mp_trace_log(eng, 2508u);
            call_guest(cpu, 0x1005021Cu, menu, 0u, 0, 0);
            mp_menu_push_page(cpu, eng, 0x459u);
            mem_w8(eng + 0x318u, 0u);
            mem_w8(eng + 0x319u, 0u);
            break;

        case 11: /* Kicked */
            mp_trace_log(eng, 2510u);
            call_guest(cpu, 0x1005021Cu, menu, 0u, 0, 0);
            mp_menu_push_page(cpu, eng, 0x45Bu);
            mem_w8(eng + 0x318u, 0u);
            mem_w8(eng + 0x319u, 0u);
            break;

        default:
            break;
        }
    } else if (role == 2) {
        switch (msg) {
        case 0:
            mp_trace_log(eng, 2509u);
            mp_fatal_error(cpu, eng);
            break;

        case 2: { /* Client key mask */
            mp_trace_log(eng, 2514u);
            uint32_t slot = mem_r32(eng + 0x16CCu + conn_id * 4u);
            uint8_t km = des8_at(cpu, des_va, 1u);
            uint32_t buf_idx = mem_r32(eng + 0x171Cu);
            if (!g_rt.use_virtual_time && slot >= 1u && slot <= 3u) {
                uint8_t sent = s_mp_host_buf.sent[slot];
                s_mp_host_buf.valid[slot]    = 1u;
                s_mp_host_buf.latest[slot]   = km;
                s_mp_host_buf.fell[slot]    |= (uint8_t)(sent & (uint8_t)(~km));
                s_mp_host_buf.latched[slot] |= (uint8_t)((uint8_t)(~sent) & km);
                s_mp_host_buf.repress[slot] |= (uint8_t)(s_mp_host_buf.fell[slot] & km);
                uint8_t eff = (uint8_t)((km | s_mp_host_buf.latched[slot]) &
                                        (uint8_t)(~s_mp_host_buf.repress[slot]));
                mem_w8(eng + 0x170Du + slot + (buf_idx << 3), eff);
            } else {
                mem_w8(eng + 0x170Du + slot + (buf_idx << 3), km);
            }
            break;
        }
        case 3: { /* Client requested pause */
            mp_trace_log(eng, 2510u);
            if (mem_r32(eng + 0x314u) == 8u) return;
            mem_w8(eng + 0x32Cu, mem_r8(eng + 0x16CCu + conn_id * 4u));
            mp_pause(cpu, eng, 1u);
            break;
        }
        case 5: { /* Client requested continue */
            mp_trace_log(eng, 2560u);
            uint32_t view = mem_r32(eng + ENG_OFF_VIEW);
            if (mem_r32(view + 0x4Cu) != 0u &&
                (call_guest(cpu, 0x10050638u, menu, 0x45Cu, 0, 0) & 0xFFu) != 0u) {
                mp_trace_log(eng, 2561u);
                mp_set_comms_state(cpu, eng, 0x0Cu, 1u);
            } else {
                mp_trace_log(eng, 2562u);
                mem_w8(eng + 0x32Cu, mem_r8(eng + 0x17A4u));
                mp_pause(cpu, eng, 1u);
                call_guest(cpu, 0x10050364u, menu, 0, 0, 0);
            }
            break;
        }
        case 6: { /* Client requested endgame */
            mp_trace_log(eng, 2512u);
            mem_w8(eng + 0x32Du, mem_r8(eng + 0x16CCu + conn_id * 4u));
            mp_set_comms_state(cpu, eng, 9u, 1u);
            break;
        }
        case 12: { /* ClientCanContinue ack */
            mp_trace_log(eng, 2513u);
            uint32_t slot = mem_r32(eng + 0x16CCu + conn_id * 4u);
            mem_w8(eng + 0x16B8u + slot, 1u);

            uint32_t all_ready = 1u;
            for (uint32_t i = 1u; i <= 3u; i++) {
                if (mem_r32(eng + 0x16BCu + i * 4u) != 0xFFu && mem_r8(eng + 0x16B8u + i) == 0u) {
                    all_ready = 0u;
                }
            }
            if (all_ready) {
                mp_set_comms_state(cpu, eng, 0x0Eu, 1u);
            }
            break;
        }
        default:
            break;
        }
    }
}

bool decomp_engine_mp_on_receive_data(Cpu *cpu) {
    mp_on_receive_data(cpu, cpu->r[0], cpu->r[1], cpu->r[2]);
    return true;
}

/* ============================================================================
 * 0x100101D0: MGameCommsDiscoveryObserver::FoundDevice(dev_info, err)
 * ============================================================================ */
static uint16_t des16_at(Cpu *cpu, uint32_t des_va, uint32_t idx) {
    uint32_t ptr = call_guest(cpu, IMP_TDESC16_ATC, des_va, idx, 0, 0);
    return (uint16_t)(mem_r8(ptr) | ((uint16_t)mem_r8(ptr + 1u) << 8));
}

static bool des16_starts_with_6r45(Cpu *cpu, uint32_t des_va) {
    int32_t len = (int32_t)(mem_r32(des_va) & 0x0FFFFFFFu);
    if (len <= 3) return false;
    return des16_at(cpu, des_va, 0u) == '6'
        && des16_at(cpu, des_va, 1u) == 'R'
        && des16_at(cpu, des_va, 2u) == '4'
        && des16_at(cpu, des_va, 3u) == '5';
}

static void mp_found_device(Cpu *cpu, uint32_t eng, uint32_t dev_info_va, int32_t err) {
    if (mem_r32(eng + 0x33Cu) == 0u) return;
    mp_trace_log(eng, 2600u);

    uint32_t menu = mem_r32(eng + ENG_OFF_MENU_MGR);

    if (err == -25) { /* KErrEof — discovery finished */
        mp_trace_log(eng, 2650u);
        uint32_t page = call_guest(cpu, 0x100501E8u, menu, 0x40Bu, 0, 0);
        if (page) {
            uint32_t item41 = call_guest(cpu, 0x10052878u, page, 0x41u, 0, 0);
            call_vtable(cpu, item41, 0x0Cu, 0, 0);
            call_vtable(cpu, item41, 0x14u, 0, 0);

            uint32_t item42 = call_guest(cpu, 0x10052878u, page, 0x42u, 0, 0);
            call_vtable(cpu, item42, 0x10u, 0, 0);
            call_vtable(cpu, item42, 0x18u, 0, 0);
        }
        mem_w8(eng + 0x320u, 0u);
        return;
    }

    if (err != 0) {
        mp_trace_log(eng, 2699u);
        mp_fatal_error(cpu, eng);
        return;
    }

    mp_trace_log(eng, 2601u);

    uint32_t saved_sp = cpu->r[13];
    uint32_t copy_va = saved_sp - 0x230u;
    cpu->r[13] = copy_va;
    for (uint32_t off = 0u; off < 0x230u; off += 4u) {
        mem_w32(copy_va + off, mem_r32(dev_info_va + off));
    }

    uint32_t cur_page = call_guest(cpu, 0x100507B4u, menu, 0, 0, 0);
    if (mem_r32(cur_page + 0x1Cu) == 0x40Bu) {
        uint32_t name_des = copy_va + 0x28u;
        bool has_prefix = des16_starts_with_6r45(cpu, name_des);
        if (mem_r8(eng + 0x321u) != 0u) {
            if (has_prefix) {
                call_guest(cpu, IMP_TDES16_DELETE, name_des, 0u, 4u, 0);
                mp_trace_log(eng, 2605u);
                uint32_t item40 = call_guest(cpu, 0x10052878u, cur_page, 0x40u, 0, 0);
                call_guest(cpu, 0x1004BAF4u, item40, copy_va, 0, 0);
                call_guest(cpu, 0x10050364u, menu, 0, 0, 0);
            }
        } else {
            if (has_prefix) {
                call_guest(cpu, IMP_TDES16_DELETE, name_des, 0u, 4u, 0);
            }
            mp_trace_log(eng, 2605u);
            uint32_t item40 = call_guest(cpu, 0x10052878u, cur_page, 0x40u, 0, 0);
            call_guest(cpu, 0x1004BAF4u, item40, copy_va, 0, 0);
            call_guest(cpu, 0x10050364u, menu, 0, 0, 0);
        }
    }
    cpu->r[13] = saved_sp;
}

bool decomp_engine_mp_found_device(Cpu *cpu) {
    mp_found_device(cpu, cpu->r[0], cpu->r[1], (int32_t)cpu->r[2]);
    return true;
}

/* ============================================================================
 * 0x1001050C: Free BT Service Searcher (eng+0x334)
 * ============================================================================ */
bool decomp_engine_bt_free_searcher(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    uint32_t obj = mem_r32(eng + 0x334u);
    if (obj) {
        delete_virtual_obj(cpu, obj);
        mem_w32(eng + 0x334u, 0u);
    }
    return true;
}

/* ============================================================================
 * Multiple-Inheritance Thunks (0x10094C64..0x1009502C)
 * ============================================================================ */
bool decomp_engine_mp_found_device_thunk(Cpu *cpu) {
    mp_found_device(cpu, cpu->r[0] - 0x0Cu, cpu->r[1], (int32_t)cpu->r[2]);
    return true;
}

bool decomp_engine_mp_is_comms_active_thunk(Cpu *cpu) {
    uint32_t eng = cpu->r[0] - 0x18u;
    cpu->r[0] = (mem_r32(eng + 0x314u) != 0u) ? 1u : 0u;
    return true;
}

bool decomp_engine_mp_run_comms_sm_thunk(Cpu *cpu) {
    cpu->r[0] = mp_run_comms_sm(cpu, cpu->r[0] - 0x18u);
    return true;
}

bool decomp_engine_mp_on_client_request_thunk(Cpu *cpu) {
    mp_on_client_request(cpu, cpu->r[0] - 8u, cpu->r[1]);
    return true;
}

bool decomp_engine_mp_on_client_connected_thunk(Cpu *cpu) {
    mp_on_client_connected(cpu, cpu->r[0] - 8u, cpu->r[1], (int32_t)cpu->r[2]);
    return true;
}

bool decomp_engine_mp_on_declared_thunk(Cpu *cpu) {
    mp_on_declared(cpu, cpu->r[0] - 8u, (int32_t)cpu->r[1], cpu->r[2], (int32_t)cpu->r[3]);
    return true;
}

bool decomp_engine_mp_on_disconnect_thunk(Cpu *cpu) {
    mp_on_disconnect(cpu, cpu->r[0] - 8u, cpu->r[1], (int32_t)cpu->r[2]);
    return true;
}

bool decomp_engine_mp_on_receive_data_thunk(Cpu *cpu) {
    mp_on_receive_data(cpu, cpu->r[0] - 8u, cpu->r[1], cpu->r[2]);
    return true;
}
