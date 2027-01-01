#include "hle.h"
#include "symbian.h"
#include "iat_table.h"
#include "../decomp/view.h"
#include "../net/lan_comms.h"
#include <SDL3/SDL.h>

RuntimeState g_rt;

/* Synthetic HLE thunk registry (for C++ virtual methods of host-created Symbian objects) */
#define MAX_THUNKS 512
typedef struct ThunkEntry {
    const char *name;
    HleThunkFn  fn;
    void       *ctx;
} ThunkEntry;

static ThunkEntry s_thunks[MAX_THUNKS];
static int s_num_thunks = 0;

/* Virtual thunks sit at HLE_THUNK_BASE + 0x10000 + idx * 4 so they never collide with IAT thunks */
#define VTHUNK_BASE (HLE_THUNK_BASE + 0x10000u)

uint32_t hle_register_thunk(const char *name, HleThunkFn fn, void *ctx) {
    if (s_num_thunks >= MAX_THUNKS) {
        fprintf(stderr, "[HLE FATAL] thunk table overflow\n");
        abort();
    }
    int id = s_num_thunks++;
    s_thunks[id].name = name;
    s_thunks[id].fn = fn;
    s_thunks[id].ctx = ctx;
    return VTHUNK_BASE + (uint32_t)(id * 4);
}

void hle_thunk_dispatch(Cpu *cpu, uint32_t addr) {
    if (addr >= HLE_THUNK_BASE && addr < VTHUNK_BASE) {
        int iat_idx = (int)((addr - HLE_THUNK_BASE) / 4u);
        hle_dispatch(cpu, iat_idx);
        return;
    }
    if (addr >= VTHUNK_BASE) {
        int id = (int)((addr - VTHUNK_BASE) / 4u);
        if (id >= 0 && id < s_num_thunks) {
            if (g_rt.trace_hle > 1) {
                fprintf(stderr, "[VTHUNK] %s (r0=0x%08X r1=0x%08X r2=0x%08X lr=0x%08X)\n",
                        s_thunks[id].name, cpu->r[0], cpu->r[1], cpu->r[2], cpu->r[14]);
            }
            s_thunks[id].fn(cpu, s_thunks[id].ctx);
            return;
        }
    }
    fprintf(stderr, "[HLE FATAL] unknown thunk address 0x%08X (lr=0x%08X)\n", addr, cpu->r[14]);
    abort();
}

uint64_t rt_now_us(void) {
    if (g_rt.use_virtual_time) {
        return g_rt.virtual_time_us;
    }
    return SDL_GetTicksNS() / 1000ull;
}

/* TTrap / User::Leave / CleanupStack */
TrapFrame *hle_trap_push(Cpu *cpu, uint32_t trap_addr, uint32_t result_addr) {
    if (cpu->trap_depth >= MAX_TRAP_DEPTH) {
        fprintf(stderr, "[TRAP FATAL] trap stack overflow\n");
        abort();
    }
    TrapFrame *tf = &cpu->traps[cpu->trap_depth++];
    tf->guest_trap_addr = trap_addr;
    tf->guest_result_addr = result_addr;
    memcpy(tf->saved_r, cpu->r, sizeof(tf->saved_r));
    tf->cleanup_depth = cpu->cleanup_depth;
    tf->leave_code = 0;
    mem_w32(result_addr, 0);
    return tf;
}

void hle_trap_caught(Cpu *cpu, TrapFrame *tf) {
    int err = tf->leave_code;
    uint32_t res_addr = tf->guest_result_addr;
    memcpy(cpu->r, tf->saved_r, sizeof(cpu->r));
    mem_w32(res_addr, (uint32_t)err);
    cpu->r[0] = 1; /* TTrap::Trap returns non-zero when leave caught */
}

void hle_trap_pop(Cpu *cpu) {
    if (cpu->trap_depth > 0) {
        cpu->trap_depth--;
    }
}

void hle_leave(Cpu *cpu, int code) {
    fprintf(stderr, "[LEAVE] User::Leave(%d) at lr=0x%08X (trap_depth=%d)\n",
            code, cpu->r[14], cpu->trap_depth);
    if (cpu->trap_depth <= 0) {
        fprintf(stderr, "[LEAVE FATAL] uncaught Leave(%d)!\n", code);
        abort();
    }
    TrapFrame *tf = &cpu->traps[--cpu->trap_depth];
    /* Unwind CleanupStack down to tf->cleanup_depth */
    while (cpu->cleanup_depth > tf->cleanup_depth) {
        CleanupItem it = cpu->cleanup[--cpu->cleanup_depth];
        if (!it.ptr) continue;
        if (it.func == 0) {
            /* CBase*: call virtual destructor at vtable[+8] with flag=3 (delete) */
            guest_vcall(cpu, it.ptr, 8, 3, 0, 0);
        } else if (it.func == 1) {
            guest_free(it.ptr);
        } else {
            guest_call(cpu, it.func, it.ptr, 0, 0, 0);
        }
    }
    tf->leave_code = code;
    longjmp(tf->env, 1);
}

/* Active scheduler helpers */
ActiveObj *hle_active_find_or_add(uint32_t cactive_addr) {
    for (int i = 0; i < g_rt.num_actives; i++) {
        if (g_rt.actives[i].obj_addr == cactive_addr) return &g_rt.actives[i];
    }
    if (g_rt.num_actives >= MAX_ACTIVES) {
        fprintf(stderr, "[ACTIVE FATAL] too many active objects\n");
        abort();
    }
    ActiveObj *a = &g_rt.actives[g_rt.num_actives++];
    memset(a, 0, sizeof(*a));
    a->obj_addr = cactive_addr;
    return a;
}

void hle_active_add(uint32_t cactive_addr) {
    hle_active_find_or_add(cactive_addr);
}

void rt_pump_actives(Cpu *cpu) {
    rt_pump_actives_at(cpu, rt_now_us());
}

void rt_pump_audio_only(Cpu *cpu) {
    /* Fire pending audio callbacks */
    if (g_rt.audio.pending_open_cb && g_rt.audio.callback_obj) {
        g_rt.audio.pending_open_cb = false;
        g_rt.audio.opened = true;
        /* MMdaAudioOutputStreamCallback::MaoscOpenComplete(TInt aError) at vtable +8 */
        guest_vcall(cpu, g_rt.audio.callback_obj, 8, 0, 0, 0);
    }
    if (g_rt.audio.pending_buf_cb && g_rt.audio.callback_obj) {
        if (!g_rt.audio.can_accept_pcm || g_rt.audio.can_accept_pcm()) {
            uint32_t des = g_rt.audio.pending_buf_des;
            g_rt.audio.pending_buf_cb = false;
            g_rt.audio.pending_buf_des = 0;
            /* MMdaAudioOutputStreamCallback::MaoscBufferCopied(TInt aError, const TDesC8& aBuffer) at vtable +12 */
            guest_vcall(cpu, g_rt.audio.callback_obj, 12, 0, des, 0);
        }
    }
}

void rt_pump_actives_at(Cpu *cpu, uint64_t now) {
    uint64_t prev_pump_now = g_rt.pump_now_us;
    g_rt.pump_now_us = now;

    rt_pump_audio_only(cpu);
    lan_comms_poll(cpu);
    view_mp_client_pump(cpu, now);

    /* Check active objects */
    for (int i = 0; i < g_rt.num_actives; i++) {
        ActiveObj *a = &g_rt.actives[i];
        if (!a->obj_addr) continue;

        if (a->is_periodic && a->armed && now >= a->due_us) {
            a->due_us = now + (a->interval_us ? a->interval_us : 16000);
            if (a->cb_fn) {
                uint32_t ret = guest_call(cpu, a->cb_fn, a->cb_ptr, 0, 0, 0);
                if (ret == 0) {
                    a->armed = false;
                }
            }
            continue;
        }

        /* Standard CActive: check iActive (offset +8) and iStatus (offset +4) */
        uint32_t is_active = mem_r32(a->obj_addr + 8);
        uint32_t status    = mem_r32(a->obj_addr + 4);
        if (is_active) {
            if (a->is_timer && a->armed && now >= a->due_us) {
                a->armed = false;
                mem_w32(a->obj_addr + 4, 0); /* KErrNone */
                status = 0;
            }
            if (status != K_REQUEST_PENDING) {
                mem_w32(a->obj_addr + 8, 0); /* iActive = EFalse */
                /* CActive vtable: +8 dtor, +12 DoCancel, +16 RunL, +20 RunError */
                guest_vcall(cpu, a->obj_addr, 16, 0, 0, 0);
            }
        }
    }

    g_rt.pump_now_us = prev_pump_now;
}

/* Drain immediately-ready non-timer CActives (e.g., CSnakesView -> CScreenBlitter
 * chained right after CFrameTimer fires) in interactive mode so ticks & snapshots
 * complete in the exact same turn without 1-VSync pipeline lag. */
void rt_drain_ready_actives(Cpu *cpu) {
    if (g_rt.use_virtual_time) return;
    for (int pass = 0; pass < 4; pass++) {
        bool fired = false;
        for (int i = 0; i < g_rt.num_actives; i++) {
            ActiveObj *a = &g_rt.actives[i];
            if (!a->obj_addr || a->is_timer || a->is_periodic) continue;
            uint32_t is_active = mem_r32(a->obj_addr + 8);
            uint32_t status    = mem_r32(a->obj_addr + 4);
            if (is_active && status != K_REQUEST_PENDING) {
                mem_w32(a->obj_addr + 8, 0);
                guest_vcall(cpu, a->obj_addr, 16, 0, 0, 0);
                fired = true;
            }
        }
        if (!fired) break;
    }
}

void rt_send_key(Cpu *cpu, int scan_code, int key_code, int event_type) {
    /* TKeyEvent layout (16 bytes): iCode(0), iScanCode(4), iModifiers(8), iRepeats(12) */
    uint32_t ev = guest_alloc_zero(16);
    mem_w32(ev + 0, (uint32_t)key_code);
    mem_w32(ev + 4, (uint32_t)scan_code);
    mem_w32(ev + 8, 0);
    mem_w32(ev + 12, 0);

    /* Deliver directly to CSnakesAppUi::HandleKeyEventL (vtable +32) */
    if (g_rt.appui_addr) {
        guest_vcall(cpu, g_rt.appui_addr, 32, ev, (uint32_t)event_type, 0);
    }
    guest_free(ev);
}

void rt_dump_ppm(const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", SCREEN_W, SCREEN_H);
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++) {
        uint32_t c = g_rt.screen_rgba[i];
        uint8_t rgb[3] = { (uint8_t)((c >> 16) & 0xFF), (uint8_t)((c >> 8) & 0xFF), (uint8_t)(c & 0xFF) };
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

void hle_init(const char *app_dir, const char *save_dir) {
    memset(&g_rt, 0, sizeof(g_rt));
    memset(s_thunks, 0, sizeof(s_thunks));
    s_num_thunks = 0;
    snprintf(g_rt.app_dir, sizeof(g_rt.app_dir), "%s", app_dir);
    snprintf(g_rt.save_dir, sizeof(g_rt.save_dir), "%s", save_dir);
    g_rt.screen_display_mode = EColor4K;
    g_rt.audio.sample_rate = 16000;
    g_rt.audio.channels = 1;
    g_rt.audio.volume = 10;
    hle_euser_reset();
    hle_audio_net_reset();
    hle_fs_init();
    hle_gfx_init();
}

void hle_dispatch(Cpu *cpu, int iat_idx) {
    if (iat_idx < 0 || iat_idx >= IAT_COUNT) {
        SNAKES_FATAL("[HLE FATAL] bad iat_idx %d\n", iat_idx);
        abort();
    }
    const IatEntry *e = &g_iat_table[iat_idx];
    if (g_rt.trace_hle > 1) {
        fprintf(stderr, "[HLE] %s@%d %s (r0=0x%08X r1=0x%08X r2=0x%08X r3=0x%08X lr=0x%08X)\n",
                e->dll, e->ordinal, e->name, cpu->r[0], cpu->r[1], cpu->r[2], cpu->r[3], cpu->r[14]);
    }
    if (strcmp(e->dll, "EUSER") == 0) {
        if (hle_euser(cpu, e->ordinal, e->name)) return;
    } else if (strcmp(e->dll, "EFSRV") == 0 || strcmp(e->dll, "ESTOR") == 0 ||
               strcmp(e->dll, "BAFL") == 0  || strcmp(e->dll, "EZLIB") == 0) {
        if (hle_fs(cpu, e->dll, e->ordinal, e->name)) return;
    } else if (strcmp(e->dll, "FBSCLI") == 0 || strcmp(e->dll, "BITGDI") == 0 ||
               strcmp(e->dll, "WS32") == 0   || strcmp(e->dll, "CONE") == 0 ||
               strcmp(e->dll, "AVKON") == 0  || strcmp(e->dll, "EIKCORE") == 0 ||
               strcmp(e->dll, "EIKCOCTL") == 0 || strcmp(e->dll, "GDI") == 0 ||
               strcmp(e->dll, "EGUL") == 0   || strcmp(e->dll, "HAL") == 0 ||
               strcmp(e->dll, "APPARC") == 0) {
        if (hle_gfx(cpu, e->dll, e->ordinal, e->name)) return;
    } else {
        if (hle_audio_net(cpu, e->dll, e->ordinal, e->name)) return;
    }

    SNAKES_FATAL("[HLE UNIMPL] %s@%d %s (r0=0x%08X r1=0x%08X r2=0x%08X r3=0x%08X lr=0x%08X)\n",
                 e->dll, e->ordinal, e->name, cpu->r[0], cpu->r[1], cpu->r[2], cpu->r[3], cpu->r[14]);
    abort();
}
