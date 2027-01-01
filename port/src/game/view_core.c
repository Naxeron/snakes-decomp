/*
 * Clean-room C decompilation of Snakes (6r45_1.app) HUD Banners, System Agent
 * Monitors, CSnakesView (DirectScreenAccess + Game Loop), Frame/Backlight
 * Timers & Screen Blitter (0x10022348..0x10024BE7 + 9 MI thunks, 89 entries).
 */
#include "view.h"
#include "engine.h"
#include "math3d.h"
#include "camera3d.h"
#include "../runtime/mem.h"
#include "../runtime/hle.h"
#include "../runtime/interp.h"

#include <string.h>

extern void recomp_call(Cpu *cpu, uint32_t addr);

/* ================= Imported Symbian Stubs ================= */
#define IMP_CCOEENV_STATIC              0x1009250Cu
#define IMP_CEIKAPPUI_APPLICATION       0x1009284Cu
#define IMP_CBASE_CTOR                  0x10092D4Cu
#define IMP_BUILTIN_DELETE              0x10092DDCu
#define IMP_CLEANUPSTACK_POP            0x10092E5Cu
#define IMP_USER_LEAVE_IF_ERR           0x10092E6Cu
#define IMP_RHANDLE_CLOSE               0x10092E7Cu
#define IMP_USER_TICK_COUNT             0x10092E8Cu
#define IMP_CACTIVE_CANCEL              0x10092E9Cu
#define IMP_TDES16_COPY                 0x10092F0Cu
#define IMP_TBUFBASE8_CTOR              0x10092F3Cu
#define IMP_TBUFBASE16_CTOR             0x10092E0Cu
#define IMP_USER_REQUEST_COMPLETE       0x1009314Cu
#define IMP_CACTIVE_CTOR                0x1009316Cu
#define IMP_CBASE_NEW_L                 0x1009317Cu
#define IMP_CLEANUPSTACK_PUSH_L         0x1009318Cu
#define IMP_CACTIVE_DTOR                0x1009319Cu
#define IMP_CACTIVESCHED_ADD            0x100931ACu
#define IMP_CACTIVE_SET_ACTIVE          0x100931BCu
#define IMP_TDES16_APPEND               0x100931FCu
#define IMP_TDESC8_ATC                  0x1009324Cu
#define IMP_USER_RESET_INACTIVITY       0x100932CCu
#define IMP_TRECT_CTOR                  0x100932ECu
#define IMP_USER_COMPRESS_HEAPS         0x100932FCu
#define IMP_TPTRC16_CTOR_DES            0x1009330Cu
#define IMP_TDES16_FILLZ                0x1009331Cu
#define IMP_TRECT_CTOR_SIZE             0x1009332Cu
#define IMP_CTIMER_AFTER                0x1009333Cu
#define IMP_CTIMER_CTOR                 0x1009334Cu
#define IMP_CTIMER_DTOR                 0x1009335Cu
#define IMP_CTIMER_CONSTRUCT_L          0x1009336Cu
#define IMP_CTIMER_DO_CANCEL            0x1009337Cu
#define IMP_USER_INACTIVITY_TIME        0x1009338Cu
#define IMP_CFBS_SCREEN_UPDATE          0x1009395Cu
#define IMP_CFBS_BITGC_SET_CLIP         0x1009396Cu
#define IMP_CDSA_NEW_L                  0x10093A3Cu
#define IMP_RWINBASE_SIZE               0x10093A4Cu
#define IMP_CWSBITMAP_CTOR              0x10093A5Cu
#define IMP_CWSBITMAP_CREATE            0x10093A6Cu
#define IMP_CDSA_START_L                0x10093A7Cu
#define IMP_RFS_CONNECT                 0x10093BECu
#define IMP_TPARSE_CTOR                 0x10093C4Cu
#define IMP_TPARSE_SET                  0x10093C5Cu
#define IMP_TPARSEBASE_DRIVE_PATH       0x10093C6Cu
#define IMP_TVOLUMEINFO_CTOR            0x10093CDCu
#define IMP_RFS_VOLUME                  0x10093CFCu
#define IMP_RFS_DRIVELIST               0x10093D2Cu
#define IMP_CMSVSESSION_OPEN_ASYNC_L    0x1009483Cu
#define IMP_RSYSAGENT_CTOR              0x1009484Cu
#define IMP_TSYSAGENT_EVENT_CTOR        0x1009485Cu
#define IMP_RSYSAGENT_CONNECT           0x1009486Cu
#define IMP_RSYSAGENT_GET_STATE         0x1009487Cu
#define IMP_TSYSAGENT_SET_STATUS        0x1009488Cu
#define IMP_TSYSAGENT_SET_UID           0x1009489Cu
#define IMP_RSYSAGENT_NOTIFY            0x100948ACu
#define IMP_RSYSAGENT_CANCEL            0x100948BCu
#define IMP_TSYSAGENT_STATE             0x100948CCu

#define UID_CHARGER_STATE               0x100052C9u
#define UID_KEYLOCK_STATE               0x100052CAu
#define UID_CALL_STATE                  0x100052CBu

/* ================= Helpers ================= */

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

static uint32_t call_vtbl(Cpu *cpu, uint32_t obj, uint32_t slot_off,
                          uint32_t r1, uint32_t r2) {
    uint32_t vtbl = mem_r32(obj);
    return call_guest(cpu, mem_r32(vtbl + slot_off), obj, r1, r2, 0);
}

static void delete_cbase(Cpu *cpu, uint32_t obj) {
    if (obj) call_vtbl(cpu, obj, 8u, 3u, 0u);
}

static int32_t trap_call_view(Cpu *cpu, uint32_t target,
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

static inline int32_t fx12_mul(int32_t a, int32_t b) {
    return (int32_t)(((int64_t)a * (int64_t)b) >> 12);
}

static inline int32_t fx12_trunc_int(int32_t v) {
    return (v < 0) ? (((v - 1) >> 12) + 1) : (v >> 12);
}

static void hud_draw_vector_glyph(Cpu *cpu, uint32_t rend, uint32_t font_va,
                                  uint8_t ch, int32_t color) {
    uint32_t saved_sp = cpu->r[13];
    uint32_t mat_va = saved_sp - 0x28u;
    uint32_t stk_va = saved_sp - 0x30u;
    cpu->r[13] = stk_va;

    uint32_t arr_verts = mem_r32(font_va + 4u);
    uint32_t arr_polys = mem_r32(font_va + 8u);
    uint32_t arr_norms = mem_r32(font_va + 12u);
    uint32_t v_va = mem_r32(arr_verts + (uint32_t)ch * 4u);
    uint32_t p_va = mem_r32(arr_polys + (uint32_t)ch * 4u);
    uint32_t n_va = mem_r32(arr_norms + (uint32_t)ch * 4u);

    uint32_t override_va = 0u;
    if (color != -1) {
        mem_w32(mat_va + 0x00u, 0u);
        mem_w32(mat_va + 0x04u, (uint32_t)color);
        mem_w32(mat_va + 0x08u, 2u);
        mem_w32(mat_va + 0x0Cu, 1u);
        mem_w32(mat_va + 0x10u, 0u);
        mem_w32(mat_va + 0x14u, 0u);
        mem_w32(mat_va + 0x20u, 0u);
        override_va = mat_va;
    }

    mem_w32(stk_va + 0u, n_va);
    mem_w32(stk_va + 4u, override_va);
    call_guest(cpu, 0x1002CF38u, rend, 0x22u, v_va, p_va);
    cpu->r[13] = saved_sp;
}

static bool engine_is_mp_lockstep(uint32_t eng) {
    uint8_t mode = mem_r8(eng + ENG_OFF_GAME_MODE);
    if (mode == 0u || mode == 1u) return false;
    uint32_t st = mem_r32(eng + ENG_OFF_STATE);
    return (st == 2u || st == 0x10u);
}

/* ================= High-FPS MP Client Tick Pacer =================
 * Host lockstep ticks run at exact 16 Hz (62,500 us). On the Client, packets arrive
 * asynchronously with Wi-Fi jitter. In interactive high-FPS mode, this pacer decouples
 * interpolation phase from the unsynchronized local CFrameTimer and plays queued Host
 * ticks at a steady ~62.5 ms cadence (1 tick per snapshot), adapting playback rate
 * gently by queue depth and packet dwell headroom to eliminate freezes & teleports
 * without breaking lockstep determinism.
 */
#define MP_CLIENT_BASE_PERIOD_US      62500ull
#define MP_CLIENT_MIN_TARGET_DWELL_US 10000ull
#define MP_CLIENT_MAX_TARGET_DWELL_US 95000ull
#define MP_CLIENT_MAX_CATCHUP_Q       5u

typedef struct MpClientPacer {
    uint32_t view_va;
    uint32_t timing_epoch;
    bool     active;
    bool     starved;
    uint64_t tick_start_us;
    uint64_t period_us;
    uint64_t next_due_us;
    uint64_t target_dwell_us;
    uint64_t min_dwell_us;
    uint32_t dwell_samples;
    uint32_t clean_ticks;
    uint64_t trim_per_tick_us;
    uint64_t pkt_rx_us[256];
} MpClientPacer;

static MpClientPacer s_mp_pacer;

static void view_trigger_step(Cpu *cpu, uint32_t view);

static inline uint64_t mp_pacer_now_us(void) {
    return (g_rt.pump_now_us > 0) ? g_rt.pump_now_us : rt_now_us();
}

static bool mp_is_client_lockstep(uint32_t eng) {
    return eng != 0u && engine_is_mp_lockstep(eng) && mem_r8(eng + 0x338u) == 0u;
}

static void mp_pacer_reset(void) {
    s_mp_pacer.active           = false;
    s_mp_pacer.starved          = false;
    s_mp_pacer.tick_start_us    = 0;
    s_mp_pacer.period_us        = MP_CLIENT_BASE_PERIOD_US;
    s_mp_pacer.next_due_us      = 0;
    s_mp_pacer.target_dwell_us  = MP_CLIENT_MIN_TARGET_DWELL_US;
    s_mp_pacer.min_dwell_us     = UINT64_MAX;
    s_mp_pacer.dwell_samples    = 0;
    s_mp_pacer.clean_ticks      = 0;
    s_mp_pacer.trim_per_tick_us = 0;
    interp_set_external_clock(false);
}

static uint64_t mp_pacer_choose_period(uint8_t q_after, uint64_t dwell_us, bool first_tick) {
    if (dwell_us < s_mp_pacer.min_dwell_us) {
        s_mp_pacer.min_dwell_us = dwell_us;
    }
    s_mp_pacer.dwell_samples++;
    s_mp_pacer.clean_ticks++;

    if (dwell_us < s_mp_pacer.target_dwell_us) {
        s_mp_pacer.trim_per_tick_us = 0;
    }

    /* Slowly decay learned jitter cushion when network stays stall-free for >= 32 ticks (~2 s) */
    if (s_mp_pacer.clean_ticks >= 32u) {
        s_mp_pacer.clean_ticks = 0;
        if (s_mp_pacer.target_dwell_us > MP_CLIENT_MIN_TARGET_DWELL_US) {
            uint64_t dec = 8000ull;
            if (s_mp_pacer.target_dwell_us > MP_CLIENT_MIN_TARGET_DWELL_US + dec) {
                s_mp_pacer.target_dwell_us -= dec;
            } else {
                s_mp_pacer.target_dwell_us = MP_CLIENT_MIN_TARGET_DWELL_US;
            }
        }
    }

    if (q_after >= 3u) {
        s_mp_pacer.min_dwell_us     = UINT64_MAX;
        s_mp_pacer.dwell_samples    = 0;
        s_mp_pacer.trim_per_tick_us = 0;
        return 46875ull; /* -25% smooth catch-up */
    }
    if (q_after == 2u) {
        s_mp_pacer.min_dwell_us     = UINT64_MAX;
        s_mp_pacer.dwell_samples    = 0;
        s_mp_pacer.trim_per_tick_us = 0;
        return 51500ull; /* -17.6% smooth catch-up */
    }
    if (q_after == 1u) {
        /* Only drain a 1-tick buffer when dwell exceeds our learned jitter target */
        if (dwell_us > s_mp_pacer.target_dwell_us + 8000ull) {
            s_mp_pacer.min_dwell_us     = UINT64_MAX;
            s_mp_pacer.dwell_samples    = 0;
            s_mp_pacer.trim_per_tick_us = 0;
            return 56250ull; /* -10% smooth catch-up */
        }
        return MP_CLIENT_BASE_PERIOD_US;
    }

    if (first_tick) {
        return MP_CLIENT_BASE_PERIOD_US + 6000ull;
    }

    if (s_mp_pacer.dwell_samples >= 16u) {
        uint64_t min_d = s_mp_pacer.min_dwell_us;
        s_mp_pacer.min_dwell_us  = UINT64_MAX;
        s_mp_pacer.dwell_samples = 0;
        if (min_d > s_mp_pacer.target_dwell_us + 4000ull) {
            uint64_t excess = min_d - s_mp_pacer.target_dwell_us;
            uint64_t trim = excess / 16ull;
            if (trim < 500ull)  trim = 500ull;
            if (trim > 2000ull) trim = 2000ull;
            s_mp_pacer.trim_per_tick_us = trim;
        } else {
            s_mp_pacer.trim_per_tick_us = 0;
        }
    }

    return MP_CLIENT_BASE_PERIOD_US - s_mp_pacer.trim_per_tick_us;
}

void view_mp_client_on_tick_queued(uint8_t slot) {
    s_mp_pacer.pkt_rx_us[slot] = mp_pacer_now_us();
}

void view_mp_client_pump(Cpu *cpu, uint64_t now_us) {
    uint32_t view = s_mp_pacer.view_va;
    if (!view || mem_r32(view) != 0x1009B588u) return;

    uint32_t eng = mem_r32(view + 0x70u);
    if (!mp_is_client_lockstep(eng) || !interp_is_active()) {
        if (s_mp_pacer.active) {
            mp_pacer_reset();
        }
        return;
    }

    uint32_t cur_epoch = interp_get_timing_epoch();
    if (s_mp_pacer.active && s_mp_pacer.timing_epoch != cur_epoch) {
        mp_pacer_reset();
    }

    uint8_t rd = mem_r8(eng + 0x1819Cu);
    uint8_t wr = mem_r8(eng + 0x1819Du);
    uint8_t pending = (uint8_t)(wr - rd);

    if (pending > 0u) {
        if (!s_mp_pacer.active || now_us >= s_mp_pacer.next_due_us) {
            view_trigger_step(cpu, view);
        }
    } else if (s_mp_pacer.active && now_us >= s_mp_pacer.next_due_us) {
        s_mp_pacer.starved = true;
    }
}

/* ============================================================================
 * 0x10022348: CgameEngine::DrawHudBanners — "snakes", "ngage", extra life, "ko"
 * ============================================================================ */
bool decomp_engine_draw_hud_banners(Cpu *cpu) {
    uint32_t eng = cpu->r[0];

    /* 1. "snakes" 6-letter bonus banner (eng+0x18AA4) */
    if (mem_r8(eng + 0x18AA4u) != 0u) {
        uint32_t rend = mem_r32(eng + ENG_OFF_RENDERER);
        mem_w8(rend + 0x288u, 0u);
        int32_t lit_mask = (int32_t)mem_r32(eng + 0x18AA8u);
        int32_t hi_mask = (int32_t)mem_r32(eng + 0x18AACu);
        int32_t x_pos = 0x12;
        static const char word[6] = { 's', 'n', 'a', 'k', 'e', 's' };

        for (int i = 0; i < 6; i++) {
            int32_t color = (lit_mask & 1) ? 0x0FFF : 0x0888;
            int32_t scale_fx;
            CRenderer3D *r = (CRenderer3D *)mem_ptr(rend);
            if (hi_mask & 1) {
                rend_set_z_order(r, -10);
                scale_fx = 0x1400;
                if (mem_r8(eng + 0x18AB8u) & 2u) scale_fx += 0x400;
            } else {
                rend_set_z_order(r, 0);
                scale_fx = 0x1000;
            }

            int32_t base_s = (int32_t)mem_r32(eng + 0x18AB0u);
            mat4_set_scale(&r->iModelMatrix, fx12_mul(scale_fx, base_s));
            r->iModelMatrix.m[1][1] = -r->iModelMatrix.m[1][1];

            TMatrix4x4 rot_z, prod;
            mat4_set_rotate_z(&rot_z, (int32_t)mem_r32(eng + 0x18AB4u));
            mat4_mul(&prod, &r->iModelMatrix, &rot_z);
            r->iModelMatrix = prod;
            mat4_set_translation_xyz(&r->iModelMatrix, x_pos << 12, 0x4C000, 0);

            uint32_t menu = mem_r32(eng + ENG_OFF_MENU_MGR);
            uint32_t font_va = mem_r32(menu + 0x284u);
            hud_draw_vector_glyph(cpu, rend, font_va, (uint8_t)word[i], color);

            x_pos += 0x1C;
            lit_mask >>= 1;
            hi_mask >>= 1;
        }
        mem_w8(mem_r32(eng + ENG_OFF_RENDERER) + 0x288u, 1u);
    }

    /* 2. "ngage" 5-letter bonus banner (eng+0x18AC4) */
    if (mem_r8(eng + 0x18AC4u) != 0u) {
        uint32_t rend = mem_r32(eng + ENG_OFF_RENDERER);
        mem_w8(rend + 0x288u, 0u);
        int32_t lit_mask = (int32_t)mem_r32(eng + 0x18AC8u);
        int32_t hi_mask = (int32_t)mem_r32(eng + 0x18ACCu);
        int32_t x_pos = 0x1C;
        static const char word[5] = { 'n', 'g', 'a', 'g', 'e' };

        for (int i = 0; i < 5; i++) {
            int32_t color = (lit_mask & 1) ? 0x0FFF : 0x0888;
            int32_t scale_fx;
            CRenderer3D *r = (CRenderer3D *)mem_ptr(rend);
            if (hi_mask & 1) {
                rend_set_z_order(r, -10);
                scale_fx = 0x3C00;
                if (mem_r8(eng + 0x18AD8u) & 2u) scale_fx += 0x400;
            } else {
                rend_set_z_order(r, 0);
                scale_fx = 0x3000;
            }

            mat4_set_scale(&r->iModelMatrix, scale_fx);
            r->iModelMatrix.m[1][1] = -r->iModelMatrix.m[1][1];

            TMatrix4x4 rot_y, rot_z, prod;
            int32_t ang_y = (0x1000 - (int32_t)mem_r32(eng + 0x18AD0u)) >> 2;
            mat4_set_rotate_y(&rot_y, ang_y);
            mat4_mul(&prod, &r->iModelMatrix, &rot_y);
            r->iModelMatrix = prod;

            int32_t roll = (int32_t)mem_r32(eng + 0x18AD4u);
            mat4_set_rotate_z(&rot_z, -roll);
            mat4_mul(&prod, &r->iModelMatrix, &rot_z);
            r->iModelMatrix = prod;

            int32_t shift_x = fx12_trunc_int(roll * 0x96);
            mat4_set_translation_xyz(&r->iModelMatrix, (x_pos - shift_x) << 12, 0x4C000, 0);

            uint32_t menu = mem_r32(eng + ENG_OFF_MENU_MGR);
            uint32_t font_va = mem_r32(menu + 0x284u);
            hud_draw_vector_glyph(cpu, rend, font_va, (uint8_t)word[i], color);

            x_pos += 0x1E;
            lit_mask >>= 1;
            hi_mask >>= 1;
        }
        mem_w8(mem_r32(eng + ENG_OFF_RENDERER) + 0x288u, 1u);
    }

    /* 3. Extra-life sprite popup (eng+0x18AE4) */
    if (mem_r8(eng + 0x18AE4u) != 0u) {
        int32_t alpha = -1;
        if (mem_r32(eng + 0x18AFCu) == 3u) {
            alpha = 0x0F - ((int32_t)mem_r32(eng + 0x18AF8u) << 1);
        }
        uint32_t rend = mem_r32(eng + ENG_OFF_RENDERER);
        uint32_t spr = mem_r32(eng + ENG_OFF_LIFE_SPRITE_COPY);
        rend_submit_sprite((CRenderer3D *)mem_ptr(rend), 0x58, 0x4C, spr, false, 0, -1, -1, alpha);
    }

    /* 4. "KO" banner (eng+0x18B04) */
    if (mem_r8(eng + 0x18B04u) != 0u) {
        int32_t dx = 0;
        int32_t dy = 0;
        int32_t scale_fx = 0x8000;
        uint32_t phase = mem_r32(eng + 0x18B1Cu);
        int32_t t = (int32_t)mem_r32(eng + 0x18B10u);
        if (phase == 0u) {
            dy = 0x67 - fx12_trunc_int(fx12_mul(t, 0x67000));
            scale_fx = fx12_mul(scale_fx, t);
        } else if (phase == 2u) {
            dx = fx12_trunc_int(fx12_mul(t, 0x2C000));
            scale_fx = fx12_mul(scale_fx, 0x1000 - t);
        }

        uint32_t rend = mem_r32(eng + ENG_OFF_RENDERER);
        CRenderer3D *r = (CRenderer3D *)mem_ptr(rend);
        mat4_set_scale(&r->iModelMatrix, scale_fx);
        r->iModelMatrix.m[1][1] = -r->iModelMatrix.m[1][1];
        mat4_set_translation_xyz(&r->iModelMatrix, (0x2C - dx) << 12, (0x67 - dy) << 12, 0);

        uint32_t menu = mem_r32(eng + ENG_OFF_MENU_MGR);
        uint32_t font_va = mem_r32(menu + 0x284u);
        int32_t color = (int32_t)mem_r32(eng + 0x18B20u);
        hud_draw_vector_glyph(cpu, rend, font_va, (uint8_t)'k', color);

        mat4_set_translation_xyz(&r->iModelMatrix, (dx + 0x84) << 12, (dy + 0x67) << 12, 0);
        hud_draw_vector_glyph(cpu, rend, font_va, (uint8_t)'o', color);
    }

    return true;
}

/* ============================================================================
 * 0x10022D88: CgameEngine::AbortOnlineSessionIfActive
 * ============================================================================ */
bool decomp_engine_abort_online_if_active(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    uint32_t online = mem_r32(eng + ENG_OFF_ARENA_ONLINE);
    if (!online) return true;
    if ((call_vtbl(cpu, online, 0x4Cu, 0, 0) & 0xFFu) == 0u) return true;

    call_vtbl(cpu, mem_r32(eng + ENG_OFF_ARENA_ONLINE), 0x2Cu, 0, 0);
    uint32_t menu = mem_r32(eng + ENG_OFF_MENU_MGR);
    call_guest(cpu, 0x100503D0u, menu, 0u, 0, 0);
    uint32_t page = call_guest(cpu, 0x100501E8u, menu, 0x44Du, 0, 0);
    call_guest(cpu, 0x100500B8u, menu, page, 1u, 0);
    return true;
}

/* ============================================================================
 * 0x10022E14..0x10022EBC: CFpsAverager (16-sample sliding average)
 * ============================================================================ */
static void fps_avg_init(uint32_t obj) {
    for (uint32_t i = 0u; i < 16u; i++) mem_w32(obj + i * 4u, 0u);
    mem_w32(obj + 0x40u, 0u);
    mem_w32(obj + 0x44u, 0u);
    mem_w32(obj + 0x48u, 0u);
}

static void fps_avg_push(uint32_t obj, int32_t sample) {
    uint32_t idx = mem_r32(obj + 0x40u);
    int32_t sum = (int32_t)mem_r32(obj + 0x44u);
    int32_t old = (int32_t)mem_r32(obj + idx * 4u);
    sum -= old;
    mem_w32(obj + idx * 4u, (uint32_t)sample);
    mem_w32(obj + 0x40u, (idx + 1u) & 0x0Fu);
    sum += sample;
    mem_w32(obj + 0x44u, (uint32_t)sum);
    mem_w32(obj + 0x48u, (uint32_t)(sum >> 4));
}

bool decomp_fps_avg_ctor(Cpu *cpu) {
    fps_avg_init(cpu->r[0]);
    return true;
}

bool decomp_fps_avg_dtor(Cpu *cpu) {
    if (cpu->r[1] & 1u) call_guest(cpu, IMP_BUILTIN_DELETE, cpu->r[0], 0, 0, 0);
    return true;
}

bool decomp_fps_avg_push(Cpu *cpu) {
    fps_avg_push(cpu->r[0], (int32_t)cpu->r[1]);
    return true;
}

bool decomp_fps_avg_get(Cpu *cpu) {
    cpu->r[0] = mem_r32(cpu->r[0] + 0x48u);
    return true;
}

/* ============================================================================
 * 0x10022EC4..0x10023483: System Agent Monitors (Call, Charger, KeyLock)
 * ============================================================================ */
static uint32_t sysmon_ctor(Cpu *cpu, uint32_t obj, uint32_t vtbl) {
    call_guest(cpu, IMP_CACTIVE_CTOR, obj, 0x14u, 0, 0);
    mem_w32(obj, vtbl);
    call_guest(cpu, IMP_RSYSAGENT_CTOR, obj + 0x18u, 0, 0, 0);
    call_guest(cpu, IMP_TSYSAGENT_EVENT_CTOR, obj + 0x1Cu, 0, 0, 0);
    mem_w32(obj + 0x38u, 0u);
    mem_w32(obj + 0x3Cu, 0u);
    return obj;
}

static uint32_t sysmon_dtor(Cpu *cpu, uint32_t obj, uint32_t flags, uint32_t vtbl) {
    mem_w32(obj, vtbl);
    call_guest(cpu, IMP_CACTIVE_CANCEL, obj, 0, 0, 0);
    call_guest(cpu, IMP_RHANDLE_CLOSE, obj + 0x18u, 0, 0, 0);
    return call_guest(cpu, IMP_CACTIVE_DTOR, obj, flags, 0, 0);
}

static void sysmon_construct_l(Cpu *cpu, uint32_t obj, uint32_t obs) {
    mem_w32(obj + 0x3Cu, obs);
    uint32_t err = call_guest(cpu, IMP_RSYSAGENT_CONNECT, obj + 0x18u, 0, 0, 0);
    call_guest(cpu, IMP_USER_LEAVE_IF_ERR, err, 0, 0, 0);
}

static void sysmon_arm_event(Cpu *cpu, uint32_t obj, uint32_t uid, bool set_uid) {
    call_guest(cpu, IMP_TSYSAGENT_SET_STATUS, obj + 0x1Cu, obj + 4u, 0, 0);
    if (set_uid) call_guest(cpu, IMP_TSYSAGENT_SET_UID, obj + 0x1Cu, uid, 0, 0);
    call_guest(cpu, IMP_RSYSAGENT_NOTIFY, obj + 0x18u, obj + 0x1Cu, 0, 0);
    call_guest(cpu, IMP_CACTIVE_SET_ACTIVE, obj, 0, 0, 0);
}

/* --- Call monitor (0x1009B564, UID 0x100052CB) --- */
bool decomp_call_mon_ctor(Cpu *cpu) {
    cpu->r[0] = sysmon_ctor(cpu, cpu->r[0], 0x1009B564u);
    return true;
}

bool decomp_call_mon_new_l(Cpu *cpu) {
    uint32_t obj = call_guest(cpu, 0x10022F28u, cpu->r[0], 0, 0, 0);
    call_guest(cpu, IMP_CLEANUPSTACK_POP, 0, 0, 0, 0);
    cpu->r[0] = obj;
    return true;
}

bool decomp_call_mon_new_lc(Cpu *cpu) {
    uint32_t obs = cpu->r[0];
    uint32_t obj = call_guest(cpu, IMP_CBASE_NEW_L, 0x40u, 0, 0, 0);
    if (obj) obj = sysmon_ctor(cpu, obj, 0x1009B564u);
    call_guest(cpu, IMP_CLEANUPSTACK_PUSH_L, obj, 0, 0, 0);
    sysmon_construct_l(cpu, obj, obs);
    cpu->r[0] = obj;
    return true;
}

bool decomp_call_mon_construct_l(Cpu *cpu) {
    sysmon_construct_l(cpu, cpu->r[0], cpu->r[1]);
    return true;
}

bool decomp_call_mon_dtor(Cpu *cpu) {
    cpu->r[0] = sysmon_dtor(cpu, cpu->r[0], cpu->r[1], 0x1009B564u);
    return true;
}

bool decomp_call_mon_start(Cpu *cpu) {
    uint32_t obj = cpu->r[0];
    uint32_t st = call_guest(cpu, IMP_RSYSAGENT_GET_STATE, obj + 0x18u, UID_CALL_STATE, 0, 0);
    mem_w32(obj + 0x38u, (st != 0u) ? 1u : 0u);
    sysmon_arm_event(cpu, obj, UID_CALL_STATE, true);
    return true;
}

bool decomp_call_mon_run_l(Cpu *cpu) {
    uint32_t obj = cpu->r[0];
    uint32_t st = call_guest(cpu, IMP_RSYSAGENT_GET_STATE, obj + 0x18u, UID_CALL_STATE, 0, 0);
    uint32_t cur = mem_r32(obj + 0x38u);
    if (st != 0u && cur == 0u) {
        mem_w32(obj + 0x38u, 1u);
        call_vtbl(cpu, mem_r32(obj + 0x3Cu), 8u, 1u, 0);
    } else if (st == 0u && cur != 0u) {
        mem_w32(obj + 0x38u, 0u);
        call_vtbl(cpu, mem_r32(obj + 0x3Cu), 8u, 0u, 0);
    }
    sysmon_arm_event(cpu, obj, UID_CALL_STATE, false);
    return true;
}

bool decomp_call_mon_do_cancel(Cpu *cpu) {
    call_guest(cpu, IMP_RSYSAGENT_CANCEL, cpu->r[0] + 0x18u, 0, 0, 0);
    return true;
}

/* --- Charger monitor (0x1009B718, UID 0x100052C9) --- */
bool decomp_charger_mon_ctor(Cpu *cpu) {
    cpu->r[0] = sysmon_ctor(cpu, cpu->r[0], 0x1009B718u);
    return true;
}

bool decomp_charger_mon_new_l(Cpu *cpu) {
    uint32_t obj = call_guest(cpu, 0x10023130u, cpu->r[0], 0, 0, 0);
    call_guest(cpu, IMP_CLEANUPSTACK_POP, 0, 0, 0, 0);
    cpu->r[0] = obj;
    return true;
}

bool decomp_charger_mon_new_lc(Cpu *cpu) {
    uint32_t obs = cpu->r[0];
    uint32_t obj = call_guest(cpu, IMP_CBASE_NEW_L, 0x40u, 0, 0, 0);
    if (obj) obj = sysmon_ctor(cpu, obj, 0x1009B718u);
    call_guest(cpu, IMP_CLEANUPSTACK_PUSH_L, obj, 0, 0, 0);
    sysmon_construct_l(cpu, obj, obs);
    cpu->r[0] = obj;
    return true;
}

bool decomp_charger_mon_construct_l(Cpu *cpu) {
    sysmon_construct_l(cpu, cpu->r[0], cpu->r[1]);
    return true;
}

bool decomp_charger_mon_dtor(Cpu *cpu) {
    cpu->r[0] = sysmon_dtor(cpu, cpu->r[0], cpu->r[1], 0x1009B718u);
    return true;
}

bool decomp_charger_mon_start(Cpu *cpu) {
    uint32_t obj = cpu->r[0];
    uint32_t st = call_guest(cpu, IMP_RSYSAGENT_GET_STATE, obj + 0x18u, UID_CHARGER_STATE, 0, 0);
    mem_w32(obj + 0x38u, (st == 0u) ? 1u : 0u);
    sysmon_arm_event(cpu, obj, UID_CHARGER_STATE, true);
    return true;
}

bool decomp_charger_mon_run_l(Cpu *cpu) {
    uint32_t obj = cpu->r[0];
    int32_t st = (int32_t)call_guest(cpu, IMP_TSYSAGENT_STATE, obj + 0x1Cu, 0, 0, 0);
    if (st == 0 || st == 1) {
        uint32_t charging = (st == 0) ? 1u : 0u;
        mem_w32(obj + 0x38u, charging);
        uint32_t obs = mem_r32(obj + 0x3Cu);
        if (obs) call_vtbl(cpu, obs, 8u, charging, 0);
    }
    sysmon_arm_event(cpu, obj, UID_CHARGER_STATE, false);
    return true;
}

bool decomp_charger_mon_do_cancel(Cpu *cpu) {
    call_guest(cpu, IMP_RSYSAGENT_CANCEL, cpu->r[0] + 0x18u, 0, 0, 0);
    return true;
}

/* --- KeyLock monitor (0x1009B888, UID 0x100052CA) --- */
bool decomp_keylock_mon_ctor(Cpu *cpu) {
    cpu->r[0] = sysmon_ctor(cpu, cpu->r[0], 0x1009B888u);
    return true;
}

bool decomp_keylock_mon_new_l(Cpu *cpu) {
    uint32_t obj = call_guest(cpu, 0x10023330u, cpu->r[0], 0, 0, 0);
    call_guest(cpu, IMP_CLEANUPSTACK_POP, 0, 0, 0, 0);
    cpu->r[0] = obj;
    return true;
}

bool decomp_keylock_mon_new_lc(Cpu *cpu) {
    uint32_t obs = cpu->r[0];
    uint32_t obj = call_guest(cpu, IMP_CBASE_NEW_L, 0x40u, 0, 0, 0);
    if (obj) obj = sysmon_ctor(cpu, obj, 0x1009B888u);
    call_guest(cpu, IMP_CLEANUPSTACK_PUSH_L, obj, 0, 0, 0);
    sysmon_construct_l(cpu, obj, obs);
    cpu->r[0] = obj;
    return true;
}

bool decomp_keylock_mon_construct_l(Cpu *cpu) {
    sysmon_construct_l(cpu, cpu->r[0], cpu->r[1]);
    return true;
}

bool decomp_keylock_mon_dtor(Cpu *cpu) {
    cpu->r[0] = sysmon_dtor(cpu, cpu->r[0], cpu->r[1], 0x1009B888u);
    return true;
}

bool decomp_keylock_mon_start(Cpu *cpu) {
    sysmon_arm_event(cpu, cpu->r[0], UID_KEYLOCK_STATE, true);
    return true;
}

bool decomp_keylock_mon_run_l(Cpu *cpu) {
    uint32_t obj = cpu->r[0];
    int32_t st = (int32_t)call_guest(cpu, IMP_TSYSAGENT_STATE, obj + 0x1Cu, 0, 0, 0);
    if (st >= 0 && st <= 2) {
        uint32_t obs = mem_r32(obj + 0x3Cu);
        if (obs) call_vtbl(cpu, obs, 8u, 1u, 0);
    }
    sysmon_arm_event(cpu, obj, UID_KEYLOCK_STATE, false);
    return true;
}

bool decomp_keylock_mon_do_cancel(Cpu *cpu) {
    call_guest(cpu, IMP_RSYSAGENT_CANCEL, cpu->r[0] + 0x18u, 0, 0, 0);
    return true;
}

/* ============================================================================
 * 0x10023484..0x100246F8: CSnakesView
 * ============================================================================ */
static void view_write_vtables(uint32_t view) {
    mem_w32(view + 0x18u, 0x1009B5A0u);
    mem_w32(view + 0x1Cu, 0x1009B5C8u);
    mem_w32(view + 0x20u, 0x1009B5D8u);
    mem_w32(view + 0x24u, 0x1009B5BCu);
    mem_w32(view + 0x28u, 0x1009B5B0u);
    mem_w32(view + 0x2Cu, 0x1009B5E4u);
    mem_w32(view + 0x00u, 0x1009B588u);
}

/* 0x10023484 */
bool decomp_view_ctor(Cpu *cpu) {
    uint32_t view = cpu->r[0];
    uint32_t obs = cpu->r[1];
    uint32_t ws = cpu->r[2];
    uint32_t win = cpu->r[3];

    call_guest(cpu, IMP_CACTIVE_CTOR, view, (uint32_t)-21, 0, 0);
    view_write_vtables(view);
    mem_w32(view + 0x50u, obs);
    mem_w32(view + 0x54u, ws);
    mem_w32(view + 0x58u, win);
    call_guest(cpu, IMP_TRECT_CTOR, view + 0x78u, 0, 0, 0);
    fps_avg_init(view + 0x88u);
    mem_w32(view + 0x6Cu, 0u);
    mem_w32(view + 0x70u, 0u);
    mem_w32(view + 0x74u, 0u);
    mem_w32(view + 0x64u, 0u);
    mem_w8(view + 0xDCu, 0u);
    memset(&s_mp_pacer, 0, sizeof(s_mp_pacer));
    s_mp_pacer.view_va         = view;
    s_mp_pacer.period_us       = MP_CLIENT_BASE_PERIOD_US;
    s_mp_pacer.target_dwell_us = MP_CLIENT_MIN_TARGET_DWELL_US;
    s_mp_pacer.min_dwell_us    = UINT64_MAX;
    interp_set_external_clock(false);
    cpu->r[0] = view;
    return true;
}

/* 0x10023580 */
bool decomp_view_new_lc(Cpu *cpu) {
    uint32_t obs = cpu->r[0];
    uint32_t ws = cpu->r[1];
    uint32_t win = cpu->r[2];
    uint32_t view = call_guest(cpu, IMP_CBASE_NEW_L, 0xE8u, 0, 0, 0);
    if (view) view = call_guest(cpu, 0x10023484u, view, obs, ws, win);
    call_guest(cpu, IMP_CLEANUPSTACK_PUSH_L, view, 0, 0, 0);
    call_guest(cpu, 0x10023930u, view, 0, 0, 0);
    cpu->r[0] = view;
    return true;
}

/* 0x100235D4 */
bool decomp_view_new_l(Cpu *cpu) {
    uint32_t view = call_guest(cpu, 0x10023580u, cpu->r[0], cpu->r[1], cpu->r[2], 0);
    call_guest(cpu, IMP_CLEANUPSTACK_POP, 0, 0, 0, 0);
    cpu->r[0] = view;
    return true;
}

/* 0x100235F0 */
bool decomp_view_dtor(Cpu *cpu) {
    uint32_t view = cpu->r[0];
    uint32_t flags = cpu->r[1];
    if (view == s_mp_pacer.view_va) {
        mp_pacer_reset();
        s_mp_pacer.view_va = 0u;
    }
    view_write_vtables(view);
    call_guest(cpu, IMP_CACTIVE_CANCEL, view, 0, 0, 0);

    static const uint32_t fields[] = {
        0x34u, 0x30u, 0x40u, 0x44u, 0x60u, 0x5Cu,
        0x48u, 0x70u, 0x74u, 0x64u, 0x68u
    };
    for (size_t i = 0; i < sizeof(fields) / sizeof(fields[0]); i++) {
        uint32_t obj = mem_r32(view + fields[i]);
        if (obj) {
            delete_cbase(cpu, obj);
            mem_w32(view + fields[i], 0u);
        }
    }

    uint32_t mixer = mem_r32(view + 0x6Cu);
    if (mixer) {
        call_guest(cpu, 0x1008F37Cu, mixer, 0, 0, 0);
        delete_cbase(cpu, mem_r32(view + 0x6Cu));
        mem_w32(view + 0x6Cu, 0u);
        call_guest(cpu, IMP_USER_COMPRESS_HEAPS, 0, 0, 0, 0);
    }

    call_guest(cpu, 0x10022E44u, view + 0x88u, 2u, 0, 0);
    cpu->r[0] = call_guest(cpu, IMP_CACTIVE_DTOR, view, flags, 0, 0);
    return true;
}

/* 0x1002384C */
bool decomp_view_build_app_path(Cpu *cpu) {
    uint32_t dst_des = cpu->r[0];
    uint32_t rel_des = cpu->r[1];

    uint32_t saved_sp = cpu->r[13];
    uint32_t frame = saved_sp - 0x438u;
    cpu->r[13] = frame;

    uint32_t ptrc_dp = frame;
    uint32_t ptrc_fn = frame + 0x08u;
    uint32_t fn_buf = frame + 0x10u;
    uint32_t tparse = frame + 0x218u;

    call_guest(cpu, IMP_TPARSE_CTOR, tparse, 0, 0, 0);
    call_guest(cpu, IMP_TBUFBASE16_CTOR, fn_buf, 0x100u, 0, 0);
    call_guest(cpu, 0x100238E4u, fn_buf, 0, 0, 0);
    call_guest(cpu, IMP_TPTRC16_CTOR_DES, ptrc_fn, fn_buf, 0, 0);
    call_guest(cpu, IMP_TPARSE_SET, tparse, ptrc_fn, 0u, 0u);
    call_guest(cpu, IMP_TDES16_FILLZ, dst_des, 0, 0, 0);

    uint32_t lo = 0, hi = 0;
    call_guest_r01(cpu, IMP_TPARSEBASE_DRIVE_PATH, tparse, 0, 0, 0, &lo, &hi);
    mem_w32(ptrc_dp, lo);
    mem_w32(ptrc_dp + 4u, hi);
    call_guest(cpu, IMP_TDES16_APPEND, dst_des, ptrc_dp, 0, 0);
    call_guest(cpu, IMP_TDES16_APPEND, dst_des, rel_des, 0, 0);

    cpu->r[13] = saved_sp;
    return true;
}

/* 0x100238E4 */
bool decomp_view_get_app_full_name(Cpu *cpu) {
    uint32_t dst_des = cpu->r[0];
    uint32_t saved_sp = cpu->r[13];
    uint32_t fn_va = saved_sp - 0x208u;
    cpu->r[13] = fn_va;

    uint32_t env = call_guest(cpu, IMP_CCOEENV_STATIC, 0, 0, 0, 0);
    uint32_t appui = mem_r32(env + 0x18u);
    uint32_t app = call_guest(cpu, IMP_CEIKAPPUI_APPLICATION, appui, 0, 0, 0);
    uint32_t vtbl = mem_r32(app);
    call_guest(cpu, mem_r32(vtbl + 0x20u), fn_va, app, 0, 0); /* AppFullName sret */
    call_guest(cpu, IMP_TDES16_COPY, dst_des, fn_va, 0, 0);

    cpu->r[13] = saved_sp;
    return true;
}

/* 0x10023930: CSnakesView::ConstructL() */
bool decomp_view_construct_l(Cpu *cpu) {
    uint32_t view = cpu->r[0];
    mem_w32(view + 0x4Cu, 0u);

    uint32_t env = call_guest(cpu, IMP_CCOEENV_STATIC, 0, 0, 0, 0);
    uint32_t scr_dev = mem_r32(env + 0x3Cu);
    uint32_t ws = mem_r32(view + 0x54u);
    uint32_t win = mem_r32(view + 0x58u);
    uint32_t dsa = call_guest(cpu, IMP_CDSA_NEW_L, ws, scr_dev, win, view + 0x1Cu);
    mem_w32(view + 0x60u, dsa);

    uint32_t saved_sp = cpu->r[13];
    uint32_t frame = saved_sp - 0x20u;
    cpu->r[13] = frame;
    uint32_t size_va = frame;
    uint32_t rect_va = frame + 8u;

    call_guest(cpu, IMP_RWINBASE_SIZE, size_va, mem_r32(view + 0x58u), 0, 0);
    call_guest(cpu, IMP_TRECT_CTOR_SIZE, rect_va, size_va, 0, 0);
    for (uint32_t i = 0u; i < 4u; i++) {
        mem_w32(view + 0x78u + i * 4u, mem_r32(rect_va + i * 4u));
    }

    (void)trap_call_view(cpu, 0x10023DC0u, view, 0, 0, 0);
    call_guest(cpu, IMP_CACTIVESCHED_ADD, view, 0, 0, 0);

    /* Allocate & construct CRenderer3D (0x2C0 bytes) */
    uint32_t rend = call_guest(cpu, IMP_CBASE_NEW_L, 0x2C0u, 0, 0, 0);
    if (rend) {
        call_guest(cpu, IMP_CBASE_CTOR, rend, 0, 0, 0);
        mem_w32(rend, 0x1009B3ECu);
        mem_w32(rend + 0x170u, 0x1000u);
        mem_w32(rend + 0x184u, 0x1000u);
        mem_w32(rend + 0x198u, 0x1000u);
        mem_w32(rend + 0x1A8u, 0x1000u);
        mem_w32(rend + 0x1B8u, 0x1000u);
        mem_w32(rend + 0x1C8u, 0x1000u);
        mem_w32(rend + 0x1DCu, 2u);
        mem_w32(rend + 0x210u, 0x1000u);
    }
    call_guest(cpu, IMP_CLEANUPSTACK_PUSH_L, rend, 0, 0, 0);
    call_guest(cpu, 0x1002C398u, rend, 0, 0, 0);
    call_guest(cpu, IMP_CLEANUPSTACK_POP, 0, 0, 0, 0);
    mem_w32(view + 0x74u, rend);
    call_guest(cpu, 0x1002CAE0u, rend, view + 0x78u, 0, 0);

    /* Allocate & create offscreen CWsBitmap (176x208, EColor4K = 10) */
    uint32_t bmp = call_guest(cpu, IMP_CBASE_NEW_L, 0x20u, 0, 0, 0);
    if (bmp) call_guest(cpu, IMP_CWSBITMAP_CTOR, bmp, mem_r32(view + 0x54u), 0, 0);
    mem_w32(view + 0x64u, bmp);
    call_guest(cpu, IMP_RWINBASE_SIZE, size_va, mem_r32(view + 0x58u), 0, 0);
    call_guest(cpu, IMP_CWSBITMAP_CREATE, mem_r32(view + 0x64u), size_va, 0x0Au, 0);

    uint32_t blitter = call_guest(cpu, 0x10024B2Cu, mem_r32(view + 0x60u), mem_r32(view + 0x64u), 0, 0);
    mem_w32(view + 0x5Cu, blitter);
    call_guest(cpu, IMP_CACTIVESCHED_ADD, blitter, 0, 0, 0);
    call_guest(cpu, 0x1006F91Cu, mem_r32(view + 0x74u), view + 0x64u, 0, 0);

    /* Allocate & construct CgameEngine (0x18B94 bytes) */
    uint32_t eng = call_guest(cpu, IMP_CBASE_NEW_L, 0x18B94u, 0, 0, 0);
    if (eng) eng = call_guest(cpu, 0x100105A4u, eng, 0, 0, 0);
    call_guest(cpu, IMP_CLEANUPSTACK_PUSH_L, eng, 0, 0, 0);
    call_guest(cpu, 0x100109C0u, eng, 0, 0, 0);
    call_guest(cpu, IMP_CLEANUPSTACK_POP, 0, 0, 0, 0);
    mem_w32(view + 0x70u, eng);

    /* Allocate Groove/ADPCM Mixer */
    uint32_t mixer = call_guest(cpu, 0x1008EFFCu, eng, 0x300u, 0, 0);
    mem_w32(view + 0x6Cu, mixer);
    call_guest(cpu, 0x1000AAA4u, mem_r32(view + 0x70u), mixer, 0, 0);

    /* Wire cross-pointers between Engine, Renderer, Blitter, View */
    mem_w32(mem_r32(view + 0x70u) + ENG_OFF_RENDERER, mem_r32(view + 0x74u));
    mem_w32(mem_r32(view + 0x5Cu) + 0x2Cu, mem_r32(view + 0x70u));
    mem_w32(mem_r32(view + 0x5Cu) + 0x30u, mem_r32(view + 0x74u));
    mem_w32(mem_r32(view + 0x70u) + ENG_OFF_VIEW, view);

    /* Open messaging observer & system agent monitors */
    uint32_t msv = call_guest(cpu, IMP_CMSVSESSION_OPEN_ASYNC_L, view + 0x20u, 0, 0, 0);
    mem_w32(view + 0x34u, msv);

    uint32_t cmon = call_guest(cpu, 0x10022F0Cu, view ? (view + 0x24u) : 0u, 0, 0, 0);
    mem_w32(view + 0x30u, cmon);
    call_guest(cpu, IMP_CACTIVESCHED_ADD, cmon, 0, 0, 0);
    call_guest(cpu, 0x10022FC0u, mem_r32(view + 0x30u), 0, 0, 0);

    uint32_t chg = call_guest(cpu, 0x10023114u, view ? (view + 0x28u) : 0u, 0, 0, 0);
    mem_w32(view + 0x40u, chg);
    call_guest(cpu, IMP_CACTIVESCHED_ADD, chg, 0, 0, 0);
    call_guest(cpu, 0x100231C8u, mem_r32(view + 0x40u), 0, 0, 0);

    uint32_t kl = call_guest(cpu, 0x10023314u, view ? (view + 0x2Cu) : 0u, 0, 0, 0);
    mem_w32(view + 0x44u, kl);
    call_guest(cpu, IMP_CACTIVESCHED_ADD, kl, 0, 0, 0);
    call_guest(cpu, 0x100233C8u, mem_r32(view + 0x44u), 0, 0, 0);

    uint32_t ft = call_guest(cpu, 0x100247B0u, view + 0x18u, 0, 0, 0);
    mem_w32(view + 0x68u, ft);
    call_guest(cpu, IMP_CACTIVESCHED_ADD, ft, 0, 0, 0);

    uint32_t bl = call_guest(cpu, 0x10024918u, 0, 0, 0, 0);
    mem_w32(view + 0x48u, bl);
    call_guest(cpu, 0x10024A20u, bl, 0x78u, 0, 0);
    call_guest(cpu, IMP_CACTIVESCHED_ADD, mem_r32(view + 0x48u), 0, 0, 0);
    call_guest(cpu, 0x10024A44u, mem_r32(view + 0x48u), mem_r32(mem_r32(view + 0x40u) + 0x38u), 0, 0);

    call_guest(cpu, 0x10024648u, view, view + 0xE4u, 0, 0);
    call_guest(cpu, 0x10013118u, mem_r32(view + 0x70u), 0, 0, 0);

    cpu->r[13] = saved_sp;
    return true;
}

/* 0x10023DC0: ClearScreenBlackL */
bool decomp_view_clear_screen_black_l(Cpu *cpu) {
    uint32_t view = cpu->r[0];
    call_guest(cpu, IMP_CDSA_START_L, mem_r32(view + 0x60u), 0, 0, 0);
    uint32_t gc = mem_r32(mem_r32(view + 0x60u) + 0x18u);

    uint32_t saved_sp = cpu->r[13];
    uint32_t col_va = saved_sp - 4u;
    cpu->r[13] = col_va;
    mem_w32(col_va, 0u);
    call_vtbl(cpu, gc, 0x48u, col_va, 0); /* SetBrushColor(black) */
    call_vtbl(cpu, gc, 0x4Cu, 1u, 0);     /* SetBrushStyle(ESolidBrush) */
    call_vtbl(cpu, gc, 0x88u, view + 0x78u, 0); /* DrawRect(iRect) */
    cpu->r[13] = saved_sp;

    call_guest(cpu, IMP_CFBS_SCREEN_UPDATE, mem_r32(mem_r32(view + 0x60u) + 0x1Cu), 0, 0, 0);
    call_guest(cpu, IMP_CACTIVE_CANCEL, mem_r32(view + 0x60u), 0, 0, 0);
    return true;
}

/* 0x10023E4C: MMsvSessionObserver::HandleSessionEventL */
static void view_handle_msv_event_l(Cpu *cpu, uint32_t view, uint32_t ev) {
    if (ev == 1u) {
        call_guest(cpu, 0x1008F37Cu, mem_r32(view + 0x6Cu), 0, 0, 0);
        mem_w32(view + 0x38u, 1u);
        mem_w32(view + 0x3Cu, 0x14u);
    } else if (ev == 6u || ev == 7u || ev == 9u || ev == 11u) {
        uint32_t msv = mem_r32(view + 0x34u);
        if (msv) {
            delete_cbase(cpu, msv);
            mem_w32(view + 0x34u, 0u);
        }
    }
}

bool decomp_view_handle_msv_event_l(Cpu *cpu) {
    view_handle_msv_event_l(cpu, cpu->r[0], cpu->r[1]);
    return true;
}

/* 0x10023EDC: ResumeDsaL */
bool decomp_view_resume_dsa_l(Cpu *cpu) {
    uint32_t view = cpu->r[0];
    uint32_t ft = mem_r32(view + 0x68u);
    if (mem_r32(ft + 8u) == 0u) {
        call_guest(cpu, IMP_CTIMER_AFTER, ft, 0u, 0, 0);
    }
    if (mem_r8(view + 0xDCu) != 0u) return true;

    call_guest(cpu, IMP_CDSA_START_L, mem_r32(view + 0x60u), 0, 0, 0);
    uint32_t dsa = mem_r32(view + 0x60u);
    call_guest(cpu, IMP_CFBS_BITGC_SET_CLIP, mem_r32(dsa + 0x18u), mem_r32(dsa + 0x20u), 0, 0);

    if (mem_r32(view + 0x6Cu) != 0u &&
        (call_guest(cpu, 0x1000B640u, mem_r32(view + 0x70u), 0, 0, 0) & 0xFFu) != 0u) {
        if (mem_r32(mem_r32(view + 0x30u) + 0x38u) == 0u) {
            call_guest(cpu, 0x1008F40Cu, mem_r32(view + 0x6Cu), 0, 0, 0);
        } else {
            call_guest(cpu, 0x1008F37Cu, mem_r32(view + 0x6Cu), 0, 0, 0);
        }
    }
    mem_w32(view + 0xD4u, call_guest(cpu, IMP_USER_TICK_COUNT, 0, 0, 0, 0));
    call_guest(cpu, 0x10024938u, mem_r32(view + 0x48u), 0, 0, 0);
    return true;
}

/* 0x10023F74: CancelAllActiveObjects */
bool decomp_view_cancel_all(Cpu *cpu) {
    uint32_t view = cpu->r[0];
    call_guest(cpu, IMP_CACTIVE_CANCEL, view, 0, 0, 0);
    call_guest(cpu, IMP_CACTIVE_CANCEL, mem_r32(view + 0x30u), 0, 0, 0);
    call_guest(cpu, IMP_CACTIVE_CANCEL, mem_r32(view + 0x40u), 0, 0, 0);
    call_guest(cpu, IMP_CACTIVE_CANCEL, mem_r32(view + 0x44u), 0, 0, 0);
    call_guest(cpu, IMP_CACTIVE_CANCEL, mem_r32(view + 0x60u), 0, 0, 0);
    call_guest(cpu, IMP_CACTIVE_CANCEL, mem_r32(view + 0x5Cu), 0, 0, 0);
    call_guest(cpu, IMP_CACTIVE_CANCEL, mem_r32(view + 0x48u), 0, 0, 0);
    call_guest(cpu, IMP_CACTIVE_CANCEL, mem_r32(view + 0x68u), 0, 0, 0);
    call_guest(cpu, 0x10013340u, mem_r32(view + 0x70u), 0, 0, 0);
    return true;
}

/* 0x10023FC8: StartExit */
bool decomp_view_start_exit(Cpu *cpu) {
    uint32_t view = cpu->r[0];
    if (mem_r8(view + 0xDCu) != 0u) return true;
    mem_w8(view + 0xDCu, 1u);
    mem_w32(view + 0xE0u, 4u);
    if (mem_r32(view + 0x6Cu) != 0u) {
        (void)trap_call_view(cpu, 0x1008F37Cu, mem_r32(view + 0x6Cu), 0, 0, 0);
    }
    call_guest(cpu, 0x10013360u, mem_r32(view + 0x70u), 0, 0, 0);
    uint32_t ft = mem_r32(view + 0x68u);
    if (mem_r32(ft + 8u) == 0u) {
        call_guest(cpu, IMP_CTIMER_AFTER, ft, 0u, 0, 0);
    }
    return true;
}

/* 0x10024044: TriggerGameStep (RequestComplete self + SetActive) */
static void view_trigger_step(Cpu *cpu, uint32_t view) {
    if (mem_r32(view + 8u) != 0u) return;
    uint32_t saved_sp = cpu->r[13];
    uint32_t p_va = saved_sp - 4u;
    cpu->r[13] = p_va;
    mem_w32(p_va, view + 4u);
    call_guest(cpu, IMP_USER_REQUEST_COMPLETE, p_va, 0u, 0, 0);
    call_guest(cpu, IMP_CACTIVE_SET_ACTIVE, view, 0, 0, 0);
    cpu->r[13] = saved_sp;
}

bool decomp_view_trigger_step(Cpu *cpu) {
    uint32_t view = cpu->r[0];
    s_mp_pacer.view_va = view;
    uint32_t eng = mem_r32(view + 0x70u);
    if (mp_is_client_lockstep(eng) && interp_is_active()) {
        uint32_t cur_epoch = interp_get_timing_epoch();
        if (s_mp_pacer.active && s_mp_pacer.timing_epoch != cur_epoch) {
            mp_pacer_reset();
        }
        if (s_mp_pacer.active && mp_pacer_now_us() < s_mp_pacer.next_due_us) {
            /* Packet arrived early: keep buffered until scheduled paced tick boundary */
            return true;
        }
    }
    view_trigger_step(cpu, view);
    return true;
}

/* 0x10024080: OnFrameTimerTick */
static void view_on_frame_timer(Cpu *cpu, uint32_t view) {
    s_mp_pacer.view_va = view;
    if (mem_r8(view + 0xDCu) != 0u) {
        int32_t rem = (int32_t)mem_r32(view + 0xE0u);
        mem_w32(view + 0xE0u, (uint32_t)(rem - 1));
        if (rem < 0) {
            call_vtbl(cpu, mem_r32(view + 0x50u), 8u, 0, 0); /* Exit() */
        }
        return;
    }

    uint32_t eng = mem_r32(view + 0x70u);
    if (engine_is_mp_lockstep(eng) && mem_r8(eng + 0x338u) == 0u) {
        uint32_t dt = call_guest(cpu, IMP_USER_TICK_COUNT, 0, 0, 0, 0) - mem_r32(view + 0xD4u);
        if (dt > 0x3C0u) {
            call_guest(cpu, 0x1000E7FCu, eng, 0, 0, 0);
        }
        return;
    }
    view_trigger_step(cpu, view);
}

bool decomp_view_on_frame_timer(Cpu *cpu) {
    view_on_frame_timer(cpu, cpu->r[0]);
    return true;
}

/* 0x100241C8: CSnakesView::DoCancel */
bool decomp_view_do_cancel(Cpu *cpu) {
    (void)cpu;
    return true;
}

/* 0x100241CC: OnCallStateChanged */
static void view_on_call_state(Cpu *cpu, uint32_t view, uint32_t active) {
    if (active != 0u) {
        call_guest(cpu, 0x10022D88u, mem_r32(view + 0x70u), 0, 0, 0);
    }
    uint32_t mixer = mem_r32(view + 0x6Cu);
    if (!mixer) return;
    if (active != 0u) {
        call_guest(cpu, 0x1008F37Cu, mixer, 0, 0, 0);
    } else if (mem_r32(view + 0x4Cu) != 0u) {
        call_guest(cpu, 0x1008F40Cu, mixer, 0, 0, 0);
    }
}

bool decomp_view_on_call_state(Cpu *cpu) {
    view_on_call_state(cpu, cpu->r[0], cpu->r[1]);
    return true;
}

/* 0x10024214: OnChargerStateChanged */
static void view_on_charger_state(Cpu *cpu, uint32_t view, uint32_t charging) {
    uint32_t bl = mem_r32(view + 0x48u);
    if (bl) mem_w32(bl + 0x34u, charging);
    uint32_t eng = mem_r32(view + 0x70u);
    if (eng) call_guest(cpu, 0x100215A8u, eng, 0u, 0, 0);
}

bool decomp_view_on_charger_state(Cpu *cpu) {
    view_on_charger_state(cpu, cpu->r[0], cpu->r[1]);
    return true;
}

/* 0x1002425C: PauseAndStopDsa */
static void view_pause_stop_dsa(Cpu *cpu, uint32_t view, uint32_t stop_audio) {
    mp_pacer_reset();
    if (stop_audio != 0u && mem_r32(view + 0x6Cu) != 0u) {
        (void)trap_call_view(cpu, 0x1008F37Cu, mem_r32(view + 0x6Cu), 0, 0, 0);
    }
    call_guest(cpu, IMP_CACTIVE_CANCEL, mem_r32(view + 0x60u), 0, 0, 0);
    call_guest(cpu, IMP_CACTIVE_CANCEL, mem_r32(view + 0x5Cu), 0, 0, 0);
    call_guest(cpu, IMP_CACTIVE_CANCEL, mem_r32(view + 0x48u), 0, 0, 0);
    if (mem_r8(view + 0xDCu) == 0u) {
        call_guest(cpu, IMP_CACTIVE_CANCEL, mem_r32(view + 0x68u), 0, 0, 0);
    }
    uint32_t eng = mem_r32(view + 0x70u);
    if (eng) {
        uint32_t call_active = mem_r32(mem_r32(view + 0x30u) + 0x38u);
        call_guest(cpu, 0x100215A8u, eng, call_active, 0, 0);
    }
}

bool decomp_view_pause_stop_dsa(Cpu *cpu) {
    view_pause_stop_dsa(cpu, cpu->r[0], cpu->r[1]);
    return true;
}

/* 0x100242E4: MDirectScreenAccess::Restart */
static void view_dsa_restart(Cpu *cpu, uint32_t view) {
    (void)trap_call_view(cpu, 0x10023EDCu, view, 0, 0, 0);
}

bool decomp_view_dsa_restart(Cpu *cpu) {
    view_dsa_restart(cpu, cpu->r[0]);
    return true;
}

/* 0x1002431C: MDirectScreenAccess::AbortNow */
static void view_dsa_abort_now(Cpu *cpu, uint32_t view) {
    if (mem_r32(view + 8u) != 0u) {
        call_guest(cpu, IMP_CACTIVE_CANCEL, view, 0, 0, 0);
    }
    view_pause_stop_dsa(cpu, view, 0u);
}

bool decomp_view_dsa_abort_now(Cpu *cpu) {
    view_dsa_abort_now(cpu, cpu->r[0]);
    return true;
}

/* 0x10024344: GetMenuEditorContext */
bool decomp_view_get_editor_ctx(Cpu *cpu) {
    uint32_t eng = mem_r32(cpu->r[0] + 0x70u);
    if (!eng) {
        cpu->r[0] = 0u;
        return true;
    }
    uint32_t menu = mem_r32(eng + ENG_OFF_MENU_MGR);
    cpu->r[0] = menu ? (menu + 4u) : 0u;
    return true;
}

/* 0x10024380: CSnakesView::RunL() — main frame tick & render trigger */
bool decomp_view_run_l(Cpu *cpu) {
    uint32_t view = cpu->r[0];
    s_mp_pacer.view_va = view;

    if (mem_r32(view + 0x6Cu) != 0u &&
        (call_guest(cpu, 0x1000B640u, mem_r32(view + 0x70u), 0, 0, 0) & 0xFFu) != 0u) {
        if (mem_r32(view + 0x38u) != 0u) {
            int32_t cnt = (int32_t)mem_r32(view + 0x3Cu) - 1;
            mem_w32(view + 0x3Cu, (uint32_t)cnt);
            if (cnt < 0) {
                call_guest(cpu, 0x1008F40Cu, mem_r32(view + 0x6Cu), 0, 0, 0);
                mem_w32(view + 0x38u, 0u);
            }
        } else {
            call_guest(cpu, 0x1008F46Cu, mem_r32(view + 0x6Cu), 0, 0, 0);
        }
    }

    uint32_t now = call_guest(cpu, IMP_USER_TICK_COUNT, 0, 0, 0, 0);
    if ((call_guest(cpu, 0x1001C674u, mem_r32(view + 0x70u), 0, 0, 0) & 0xFFu) != 0u) {
        mem_w32(mem_r32(view + 0x70u) + 0x18B90u, now);
    }

    uint32_t dt = now - mem_r32(view + 0xD4u);
    mem_w32(view + 0xD8u, dt);
    mem_w32(view + 0xD4u, now);

    int32_t fps_fx = 0x1000;
    if (dt != 0u) {
        int32_t denom = (int32_t)(dt << 12);
        int32_t q = (denom != 0) ? ((int32_t)0x40000000 / denom) : 0;
        fps_fx = (int32_t)(((int64_t)0x40000 * (int64_t)q) >> 18);
    }
    fps_avg_push(view + 0x88u, fps_fx);
    mem_w32(mem_r32(view + 0x5Cu) + 0x50u, dt);

    uint32_t should_draw = 1u;
    uint32_t eng = mem_r32(view + 0x70u);
    if (!engine_is_mp_lockstep(eng)) {
        if (interp_is_active()) {
            /* Phase-locked high-FPS timer guarantees exact 21.333 Hz cadence:
             * execute exactly 1 logic tick per timer fire to eliminate double-tick lurches. */
            call_guest(cpu, 0x1001C6F4u, mem_r32(view + 0x70u), 0, 0, 0);
        } else {
            uint32_t rem = mem_r32(view + 0xD8u);
            do {
                call_guest(cpu, 0x1001C6F4u, mem_r32(view + 0x70u), 0, 0, 0);
                if (rem > 3u) rem -= 3u;
            } while (rem > 3u);
        }
    } else if (mem_r8(eng + 0x338u) != 0u) {
        call_guest(cpu, 0x1000D644u, eng, 0, 0, 0);
        call_guest(cpu, 0x1001C6F4u, mem_r32(view + 0x70u), 0, 0, 0);
    } else {
        should_draw = 0u;
        if (interp_is_active()) {
            uint64_t now_us = mp_pacer_now_us();
            uint32_t cur_epoch = interp_get_timing_epoch();
            if (s_mp_pacer.active && s_mp_pacer.timing_epoch != cur_epoch) {
                mp_pacer_reset();
            }

            uint8_t rd = mem_r8(eng + 0x1819Cu);
            uint8_t wr = mem_r8(eng + 0x1819Du);
            uint8_t pending = (uint8_t)(wr - rd);

            if (pending > 0u) {
                interp_set_external_clock(true);

                /* If a severe stall queued >5 ticks (>312 ms), fast-forward to 2 remaining */
                if (pending > MP_CLIENT_MAX_CATCHUP_Q) {
                    uint8_t skip = (uint8_t)(pending - 2u);
                    for (uint8_t s = 0; s < skip; s++) {
                        call_guest(cpu, 0x1000D644u, eng, 0, 0, 0);
                        call_guest(cpu, 0x1001C6F4u, eng, 0, 0, 0);
                    }
                    rd = mem_r8(eng + 0x1819Cu);
                    s_mp_pacer.active = false;
                }

                uint64_t rx_us = s_mp_pacer.pkt_rx_us[rd];
                uint64_t dwell_us = (rx_us > 0 && now_us >= rx_us) ? (now_us - rx_us) : 0ull;

                /* Step exactly 1 authoritative tick so interp snapshots every tick cleanly */
                call_guest(cpu, 0x1000D644u, eng, 0, 0, 0);
                call_guest(cpu, 0x1001C6F4u, eng, 0, 0, 0);
                should_draw = 1u;

                uint8_t q_after = (uint8_t)(mem_r8(eng + 0x1819Du) - mem_r8(eng + 0x1819Cu));
                bool first_tick = !s_mp_pacer.active;

                if (first_tick || s_mp_pacer.starved ||
                    now_us >= s_mp_pacer.next_due_us + s_mp_pacer.period_us) {
                    if (s_mp_pacer.starved) {
                        uint64_t late_us = (now_us > s_mp_pacer.next_due_us)
                                         ? (now_us - s_mp_pacer.next_due_us) : 0ull;
                        uint64_t new_target = s_mp_pacer.target_dwell_us + late_us + 4000ull;
                        if (new_target > MP_CLIENT_MAX_TARGET_DWELL_US) {
                            new_target = MP_CLIENT_MAX_TARGET_DWELL_US;
                        }
                        s_mp_pacer.target_dwell_us  = new_target;
                        s_mp_pacer.clean_ticks      = 0;
                        s_mp_pacer.trim_per_tick_us = 0;
                        s_mp_pacer.min_dwell_us     = UINT64_MAX;
                        s_mp_pacer.dwell_samples    = 0;
                    }
                    s_mp_pacer.tick_start_us = now_us;
                } else {
                    s_mp_pacer.tick_start_us = s_mp_pacer.next_due_us;
                }

                s_mp_pacer.period_us    = mp_pacer_choose_period(q_after, dwell_us, first_tick);
                s_mp_pacer.next_due_us  = s_mp_pacer.tick_start_us + s_mp_pacer.period_us;
                s_mp_pacer.active       = true;
                s_mp_pacer.starved      = false;
                s_mp_pacer.timing_epoch = cur_epoch;

                interp_set_tick_clock(s_mp_pacer.tick_start_us, s_mp_pacer.period_us);
            }
        } else {
            if (s_mp_pacer.active) {
                mp_pacer_reset();
            }
            while ((call_guest(cpu, 0x1000D620u, eng, 0, 0, 0) & 0xFFu) != 0u) {
                call_guest(cpu, 0x1000D644u, eng, 0, 0, 0);
                call_guest(cpu, 0x1001C6F4u, eng, 0, 0, 0);
                should_draw = 1u;
            }
        }
        call_guest(cpu, 0x1000B964u, eng, 0, 0, 0);
    }

    if (mem_r32(view + 0x4Cu) != 0u && should_draw != 0u) {
        call_guest(cpu, 0x10024B4Cu, mem_r32(view + 0x5Cu), 0, 0, 0);
    }

    uint32_t end_tick = call_guest(cpu, IMP_USER_TICK_COUNT, 0, 0, 0, 0);
    mem_w32(mem_r32(view + 0x5Cu) + 0x38u, end_tick - now);

    int32_t avg_sim = (int32_t)mem_r32(view + 0x88u + 0x48u);
    mem_w32(mem_r32(view + 0x70u) + 0x19ACu, (uint32_t)(avg_sim * 10));

    int32_t avg_ren = (int32_t)mem_r32(mem_r32(view + 0x5Cu) + 0x58u + 0x48u);
    mem_w32(mem_r32(view + 0x70u) + 0x19B0u, (uint32_t)(avg_ren * 10));
    return true;
}

/* 0x100245DC: HandleKey(const TKeyEvent &, int pressed) */
bool decomp_view_handle_key(Cpu *cpu) {
    uint32_t eng = mem_r32(cpu->r[0] + 0x70u);
    if (!eng) return true;
    uint32_t scan = mem_r32(cpu->r[1] + 4u);
    call_guest(cpu, 0x10013CF0u, eng, scan, cpu->r[2], 0);
    return true;
}

/* 0x100245F0: HandleForegroundL(int fg) */
bool decomp_view_handle_foreground_l(Cpu *cpu) {
    uint32_t view = cpu->r[0];
    uint32_t fg = cpu->r[1];
    mem_w32(view + 0x4Cu, fg);
    if (fg != 0u) {
        call_guest(cpu, 0x10023EDCu, view, 0, 0, 0);
    } else {
        uint32_t saved_sp = cpu->r[13];
        uint32_t mmc_va = saved_sp - 4u;
        cpu->r[13] = mmc_va;
        call_guest(cpu, 0x10024648u, view, mmc_va, 0, 0);
        if (mem_r32(mmc_va) != mem_r32(view + 0xE4u)) {
            mem_w8(view + 0xDCu, 1u);
        }
        cpu->r[13] = saved_sp;
        view_pause_stop_dsa(cpu, view, 1u);
    }
    return true;
}

/* 0x10024648: CheckMmcPresent(int &out_present) */
bool decomp_view_check_mmc_present(Cpu *cpu) {
    uint32_t out_va = cpu->r[1];
    uint32_t saved_sp = cpu->r[13];
    uint32_t frame = saved_sp - 0x250u;
    cpu->r[13] = frame;

    uint32_t rfs_va = frame;
    uint32_t dlist_va = frame + 4u;
    uint32_t vol_va = frame + 0x28u;

    mem_w32(rfs_va, 0u);
    call_guest(cpu, IMP_TVOLUMEINFO_CTOR, vol_va, 0, 0, 0);
    call_guest(cpu, IMP_TBUFBASE8_CTOR, dlist_va, 0x1Au, 0, 0);
    mem_w32(out_va, 0u);

    int32_t err = (int32_t)call_guest(cpu, IMP_RFS_CONNECT, rfs_va, 4u, 0, 0);
    if (err == 0) {
        err = (int32_t)call_guest(cpu, IMP_RFS_DRIVELIST, rfs_va, dlist_va, 0, 0);
        if (err == 0) {
            for (uint32_t d = 0u; d <= 25u; d++) {
                uint32_t ptr = call_guest(cpu, IMP_TDESC8_ATC, dlist_va, d, 0, 0);
                if (mem_r8(ptr) & 0x20u) {
                    if (call_guest(cpu, IMP_RFS_VOLUME, rfs_va, vol_va, d, 0) == 0u) {
                        mem_w32(out_va, 1u);
                    }
                }
            }
        }
    }
    call_guest(cpu, IMP_RHANDLE_CLOSE, rfs_va, 0, 0, 0);
    cpu->r[13] = saved_sp;
    cpu->r[0] = (uint32_t)err;
    return true;
}

/* ============================================================================
 * 0x100246FC..0x10024833: CFrameTimer (CTimer)
 * ============================================================================ */
bool decomp_frametimer_ctor(Cpu *cpu) {
    uint32_t obj = cpu->r[0];
    uint32_t obs = cpu->r[1];
    call_guest(cpu, IMP_CTIMER_CTOR, obj, (uint32_t)-22, 0, 0);
    mem_w32(obj, 0x1009B2CCu);
    mem_w32(obj + 0x1Cu, obs);
    cpu->r[0] = obj;
    return true;
}

bool decomp_frametimer_dtor(Cpu *cpu) {
    uint32_t obj = cpu->r[0];
    uint32_t flags = cpu->r[1];
    mem_w32(obj, 0x1009B2CCu);
    call_guest(cpu, IMP_CACTIVE_CANCEL, obj, 0, 0, 0);
    call_guest(cpu, IMP_CACTIVE_CANCEL, obj, 0, 0, 0);
    cpu->r[0] = call_guest(cpu, IMP_CTIMER_DTOR, obj, flags, 0, 0);
    return true;
}

bool decomp_frametimer_new_lc(Cpu *cpu) {
    uint32_t obs = cpu->r[0];
    uint32_t obj = call_guest(cpu, IMP_CBASE_NEW_L, 0x20u, 0, 0, 0);
    if (obj) obj = call_guest(cpu, 0x100246FCu, obj, obs, 0, 0);
    call_guest(cpu, IMP_CLEANUPSTACK_PUSH_L, obj, 0, 0, 0);
    call_guest(cpu, IMP_CTIMER_CONSTRUCT_L, obj, 0, 0, 0);
    cpu->r[0] = obj;
    return true;
}

bool decomp_frametimer_new_l(Cpu *cpu) {
    uint32_t obj = call_guest(cpu, 0x1002476Cu, cpu->r[0], 0, 0, 0);
    call_guest(cpu, IMP_CLEANUPSTACK_POP, 0, 0, 0, 0);
    cpu->r[0] = obj;
    return true;
}

bool decomp_frametimer_construct_l(Cpu *cpu) {
    call_guest(cpu, IMP_CTIMER_CONSTRUCT_L, cpu->r[0], 0, 0, 0);
    return true;
}

bool decomp_frametimer_run_l(Cpu *cpu) {
    uint32_t obj = cpu->r[0];
    uint32_t obs = mem_r32(obj + 0x1Cu);
    uint32_t view = (obs >= 0x18u) ? (obs - 0x18u) : 0u;
    uint32_t eng = (view && mem_r32(view) == 0x1009B588u) ? mem_r32(view + 0x70u) : 0u;
    bool mp_client = mp_is_client_lockstep(eng);
    interp_set_external_clock(mp_client && interp_is_active());
    uint32_t limited = call_vtbl(cpu, obs, 0x0Cu, 0, 0) & 0xFFu;
    call_guest(cpu, IMP_CTIMER_AFTER, obj, limited ? 0xF423u : 0xB71Au, 0, 0);
    call_vtbl(cpu, mem_r32(obj + 0x1Cu), 8u, 0, 0);
    return true;
}

bool decomp_frametimer_do_cancel(Cpu *cpu) {
    call_guest(cpu, IMP_CTIMER_DO_CANCEL, cpu->r[0], 0, 0, 0);
    return true;
}

/* ============================================================================
 * 0x10024834..0x10024A4B: CBacklightTimer (CTimer)
 * ============================================================================ */
bool decomp_backlight_ctor(Cpu *cpu) {
    uint32_t obj = cpu->r[0];
    call_guest(cpu, IMP_CTIMER_CTOR, obj, 0x14u, 0, 0);
    mem_w32(obj, 0x1009B680u);
    mem_w32(obj + 0x1Cu, 0u);
    mem_w32(obj + 0x20u, 0u);
    mem_w32(obj + 0x24u, 0u);
    mem_w8(obj + 0x28u, 0u);
    mem_w32(obj + 0x2Cu, 0u);
    mem_w32(obj + 0x30u, 0u);
    mem_w32(obj + 0x34u, 0u);
    cpu->r[0] = obj;
    return true;
}

bool decomp_backlight_get_elapsed(Cpu *cpu) {
    cpu->r[0] = mem_r32(cpu->r[0] + 0x24u);
    return true;
}

bool decomp_backlight_dtor(Cpu *cpu) {
    uint32_t obj = cpu->r[0];
    uint32_t flags = cpu->r[1];
    mem_w32(obj, 0x1009B680u);
    call_guest(cpu, IMP_CACTIVE_CANCEL, obj, 0, 0, 0);
    call_guest(cpu, IMP_CACTIVE_CANCEL, obj, 0, 0, 0);
    cpu->r[0] = call_guest(cpu, IMP_CTIMER_DTOR, obj, flags, 0, 0);
    return true;
}

bool decomp_backlight_new_lc(Cpu *cpu) {
    uint32_t obj = call_guest(cpu, IMP_CBASE_NEW_L, 0x38u, 0, 0, 0);
    if (obj) obj = call_guest(cpu, 0x10024834u, obj, 0, 0, 0);
    call_guest(cpu, IMP_CLEANUPSTACK_PUSH_L, obj, 0, 0, 0);
    call_guest(cpu, IMP_CTIMER_CONSTRUCT_L, obj, 0, 0, 0);
    cpu->r[0] = obj;
    return true;
}

bool decomp_backlight_new_l(Cpu *cpu) {
    uint32_t obj = call_guest(cpu, 0x100248DCu, 0, 0, 0, 0);
    call_guest(cpu, IMP_CLEANUPSTACK_POP, 0, 0, 0, 0);
    cpu->r[0] = obj;
    return true;
}

bool decomp_backlight_construct_l(Cpu *cpu) {
    call_guest(cpu, IMP_CTIMER_CONSTRUCT_L, cpu->r[0], 0, 0, 0);
    return true;
}

bool decomp_backlight_start(Cpu *cpu) {
    uint32_t obj = cpu->r[0];
    call_guest(cpu, IMP_CTIMER_AFTER, obj, 0xF4240u, 0, 0);
    mem_w32(obj + 0x1Cu, 0u);
    mem_w32(obj + 0x20u, 0u);
    mem_w32(obj + 0x24u, 0u);
    call_guest(cpu, IMP_USER_RESET_INACTIVITY, 0, 0, 0, 0);
    mem_w8(obj + 0x28u, 0u);
    return true;
}

bool decomp_backlight_do_cancel(Cpu *cpu) {
    call_guest(cpu, IMP_CTIMER_DO_CANCEL, cpu->r[0], 0, 0, 0);
    return true;
}

bool decomp_backlight_run_l(Cpu *cpu) {
    uint32_t obj = cpu->r[0];
    call_guest(cpu, IMP_CTIMER_AFTER, obj, 0xF4240u, 0, 0);
    mem_w32(obj + 0x24u, mem_r32(obj + 0x24u) + 1u);

    int32_t inact = (int32_t)call_guest(cpu, IMP_USER_INACTIVITY_TIME, 0, 0, 0, 0);
    if (mem_r8(obj + 0x28u) == 0u && inact <= (int32_t)mem_r32(obj + 0x1Cu)) {
        mem_w32(obj + 0x1Cu, 0u);
        mem_w32(obj + 0x20u, 0u);
        mem_w32(obj + 0x24u, 0u);
    } else {
        mem_w8(obj + 0x28u, 0u);
        uint32_t keep_on = mem_r32(obj + 0x34u);
        if (keep_on != 0u || (int32_t)mem_r32(obj + 0x20u) < (int32_t)mem_r32(obj + 0x30u)) {
            if (inact > 4 || keep_on != 0u) {
                inact = 0;
                mem_w32(obj + 0x20u, mem_r32(obj + 0x20u) + 1u);
                call_guest(cpu, IMP_USER_RESET_INACTIVITY, 0, 0, 0, 0);
                mem_w8(obj + 0x28u, 1u);
            }
        }
    }
    mem_w32(obj + 0x1Cu, (uint32_t)inact);
    return true;
}

bool decomp_backlight_set_timeout(Cpu *cpu) {
    uint32_t obj = cpu->r[0];
    int32_t secs = (int32_t)cpu->r[1];
    mem_w32(obj + 0x2Cu, (uint32_t)secs);
    mem_w32(obj + 0x30u, (uint32_t)((secs / 5) - 4));
    return true;
}

bool decomp_backlight_set_keep_on(Cpu *cpu) {
    mem_w32(cpu->r[0] + 0x34u, cpu->r[1]);
    return true;
}

/* ============================================================================
 * 0x10024A4C..0x10024BE7: CScreenBlitter (CActive)
 * ============================================================================ */
bool decomp_blitter_ctor(Cpu *cpu) {
    uint32_t obj = cpu->r[0];
    uint32_t dsa = cpu->r[1];
    uint32_t bmp = cpu->r[2];
    call_guest(cpu, IMP_CACTIVE_CTOR, obj, (uint32_t)-22, 0, 0);
    mem_w32(obj, 0x1009B73Cu);
    mem_w32(obj + 0x18u, 0u);
    mem_w32(obj + 0x1Cu, 0u);
    mem_w32(obj + 0x20u, dsa);
    mem_w32(obj + 0x24u, bmp);
    mem_w8(obj + 0x28u, 0u);
    fps_avg_init(obj + 0x58u);
    cpu->r[0] = obj;
    return true;
}

bool decomp_blitter_dtor(Cpu *cpu) {
    uint32_t obj = cpu->r[0];
    uint32_t flags = cpu->r[1];
    mem_w32(obj, 0x1009B73Cu);
    call_guest(cpu, IMP_CACTIVE_CANCEL, obj, 0, 0, 0);
    call_guest(cpu, 0x10022E44u, obj + 0x58u, 2u, 0, 0);
    cpu->r[0] = call_guest(cpu, IMP_CACTIVE_DTOR, obj, flags, 0, 0);
    return true;
}

bool decomp_blitter_new_lc(Cpu *cpu) {
    uint32_t dsa = cpu->r[0];
    uint32_t bmp = cpu->r[1];
    uint32_t obj = call_guest(cpu, IMP_CBASE_NEW_L, 0xA4u, 0, 0, 0);
    if (obj) obj = call_guest(cpu, 0x10024A4Cu, obj, dsa, bmp, 0);
    call_guest(cpu, IMP_CLEANUPSTACK_PUSH_L, obj, 0, 0, 0);
    cpu->r[0] = obj;
    return true;
}

bool decomp_blitter_new_l(Cpu *cpu) {
    uint32_t obj = call_guest(cpu, 0x10024AE0u, cpu->r[0], cpu->r[1], 0, 0);
    call_guest(cpu, IMP_CLEANUPSTACK_POP, 0, 0, 0, 0);
    cpu->r[0] = obj;
    return true;
}

bool decomp_blitter_construct_l(Cpu *cpu) {
    (void)cpu;
    return true;
}

static void blitter_request_render(Cpu *cpu, uint32_t obj) {
    if (mem_r32(obj + 8u) != 0u) return;
    uint32_t saved_sp = cpu->r[13];
    uint32_t p_va = saved_sp - 4u;
    cpu->r[13] = p_va;
    mem_w32(p_va, obj + 4u);
    call_guest(cpu, IMP_USER_REQUEST_COMPLETE, p_va, 0u, 0, 0);
    call_guest(cpu, IMP_CACTIVE_SET_ACTIVE, obj, 0, 0, 0);
    cpu->r[13] = saved_sp;
}

bool decomp_blitter_request_wrap(Cpu *cpu) {
    blitter_request_render(cpu, cpu->r[0]);
    return true;
}

bool decomp_blitter_request_render(Cpu *cpu) {
    blitter_request_render(cpu, cpu->r[0]);
    return true;
}

/* 0x10024B8C: CScreenBlitter::RunL() — DrawFrame + Flush + BitBlt + Update */
bool decomp_blitter_run_l(Cpu *cpu) {
    uint32_t obj = cpu->r[0];
    call_guest(cpu, 0x10038504u, mem_r32(obj + 0x30u), 0, 0, 0);
    call_guest(cpu, 0x10017730u, mem_r32(obj + 0x2Cu), 0, 0, 0);
    call_guest(cpu, 0x1006F980u, mem_r32(obj + 0x30u), 0, 0, 0);
    interp_on_tick_end(mem_r32(obj + 0x2Cu));

    uint32_t dsa = mem_r32(obj + 0x20u);
    uint32_t gc = mem_r32(dsa + 0x18u);
    uint32_t bmp = mem_r32(obj + 0x24u);
    if (bmp) g_rt.sw_backbuf_bmp = bmp;
    call_vtbl(cpu, gc, 0xC0u, obj + 0x18u, bmp); /* BitBlt(TPoint, bmp) */
    call_guest(cpu, IMP_CFBS_SCREEN_UPDATE, mem_r32(mem_r32(obj + 0x20u) + 0x1Cu), 0, 0, 0);
    return true;
}

bool decomp_blitter_do_cancel(Cpu *cpu) {
    (void)cpu;
    return true;
}

/* ============================================================================
 * MI Thunks for Slice 11B-1
 * ============================================================================ */

/* 0x10094CF4: r0 -= 0x18 -> 0x10024164 (IsMpFramerateLimited) */
bool decomp_view_is_mp_limited_thunk(Cpu *cpu) {
    uint32_t view = cpu->r[0] - 0x18u;
    cpu->r[0] = engine_is_mp_lockstep(mem_r32(view + 0x70u)) ? 1u : 0u;
    return true;
}

/* 0x10094D0C: r0 -= 0x18 -> 0x10024080 */
bool decomp_view_on_frame_timer_thunk(Cpu *cpu) {
    view_on_frame_timer(cpu, cpu->r[0] - 0x18u);
    return true;
}

/* 0x10094D14: r0 -= 0x1C -> 0x1002431C */
bool decomp_view_dsa_abort_thunk(Cpu *cpu) {
    view_dsa_abort_now(cpu, cpu->r[0] - 0x1Cu);
    return true;
}

/* 0x10094D2C: r0 -= 0x1C -> 0x100242E4 */
bool decomp_view_dsa_restart_thunk(Cpu *cpu) {
    view_dsa_restart(cpu, cpu->r[0] - 0x1Cu);
    return true;
}

/* 0x10094D34: r0 -= 0x20 -> 0x10023E4C */
bool decomp_view_msv_event_thunk(Cpu *cpu) {
    view_handle_msv_event_l(cpu, cpu->r[0] - 0x20u, cpu->r[1]);
    return true;
}

/* 0x10094D3C: r0 -= 0x24 -> 0x100241CC */
bool decomp_view_call_state_thunk(Cpu *cpu) {
    view_on_call_state(cpu, cpu->r[0] - 0x24u, cpu->r[1]);
    return true;
}

/* 0x10094D44: r0 -= 0x28 -> 0x10024214 */
bool decomp_view_charger_state_thunk(Cpu *cpu) {
    view_on_charger_state(cpu, cpu->r[0] - 0x28u, cpu->r[1]);
    return true;
}

/* 0x10094D4C: r0 -= 0x2C -> 0x10024240 */
bool decomp_view_keylock_state_thunk(Cpu *cpu) {
    uint32_t view = cpu->r[0] - 0x2Cu;
    if (cpu->r[1] != 0u) {
        uint32_t eng = mem_r32(view + 0x70u);
        if (eng) call_guest(cpu, 0x100215A8u, eng, 0u, 0, 0);
    }
    return true;
}

/* 0x10094F6C: r0 -= 4 -> 0x10022D74 -> 0x10024880 (reset backlight counters) */
bool decomp_engine_reset_backlight_thunk(Cpu *cpu) {
    uint32_t eng = cpu->r[0] - 4u;
    uint32_t view = mem_r32(eng + ENG_OFF_VIEW);
    uint32_t bl = mem_r32(view + 0x48u);
    mem_w32(bl + 0x1Cu, 0u);
    mem_w32(bl + 0x20u, 0u);
    mem_w32(bl + 0x24u, 0u);
    mem_w8(bl + 0x28u, 0u);
    return true;
}
