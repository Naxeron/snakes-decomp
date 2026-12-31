#include "hooks.h"
#include "mem.h"
#include "hle.h"
#include "../renderer/gl_renderer.h"
#include <stdio.h>
#include <string.h>
#include <limits.h>

PortConfig g_cfg;

static uint64_t s_op_counts[32];
static uint64_t s_clear_counts[8];
static uint64_t s_fade_counts[8];
static uint64_t s_bg_cb_count = 0;
static int32_t  s_min_x = INT_MAX, s_max_x = INT_MIN;
static int32_t  s_min_z = INT_MAX, s_max_z = INT_MIN;
static uint32_t s_sprite_flags_seen = 0;

void hooks_init_defaults(void) {
    g_cfg.hd_renderer    = true;
    g_cfg.widescreen     = true;
    g_cfg.hq_audio       = true;
    g_cfg.hd_font        = true;
    g_cfg.interp_60fps   = true;
    g_cfg.hd_fog         = true;
    g_cfg.smooth_sprites    = false;
    g_cfg.skip_intro        = false;
    g_cfg.dump_dl_stats     = false;
    g_cfg.ctrl_tap_latch    = false;
    g_cfg.ctrl_turn_queue   = false;
    g_cfg.ctrl_corner_grace = 0;
    g_cfg.ctrl_steer_mode   = 0;
    g_cfg.ctrl_turn_snap    = 0;
    g_cfg.ctrl_cam_stiffness= 35;
    g_cfg.ctrl_low_latency  = false;
    memset(s_op_counts, 0, sizeof(s_op_counts));
    memset(s_clear_counts, 0, sizeof(s_clear_counts));
    memset(s_fade_counts, 0, sizeof(s_fade_counts));
    s_bg_cb_count = 0;
    s_min_x = INT_MAX; s_max_x = INT_MIN;
    s_min_z = INT_MAX; s_max_z = INT_MIN;
    s_sprite_flags_seen = 0;
}

static void record_vert(uint32_t v) {
    int32_t x = (int32_t)mem_r32(v + 0) >> 12;
    int32_t z = (int32_t)mem_r32(v + 8) >> 12;
    if (x < s_min_x) s_min_x = x;
    if (x > s_max_x) s_max_x = x;
    if (z < s_min_z) s_min_z = z;
    if (z > s_max_z) s_max_z = z;
}

void hooks_print_stats(void) {
    if (!g_cfg.dump_dl_stats) return;
    fprintf(stderr, "\n=== Display List Stats ===\n");
    fprintf(stderr, "bg_cb calls: %llu\n", (unsigned long long)s_bg_cb_count);
    fprintf(stderr, "clear modes:");
    for (int i = 0; i < 6; i++) if (s_clear_counts[i]) fprintf(stderr, " [%d]=%llu", i, (unsigned long long)s_clear_counts[i]);
    fprintf(stderr, "\nfade modes: ");
    for (int i = 0; i < 5; i++) if (s_fade_counts[i]) fprintf(stderr, " [%d]=%llu", i, (unsigned long long)s_fade_counts[i]);
    fprintf(stderr, "\nX range: [%d .. %d]  Z range: [%d .. %d]  sprite_flags=0x%X\n",
            s_min_x, s_max_x, s_min_z, s_max_z, s_sprite_flags_seen);
    fprintf(stderr, "opcodes (op - 0x70000001):\n");
    for (int i = 0; i < 28; i++) {
        if (s_op_counts[i]) fprintf(stderr, "  case %2d (0x%08X): %llu\n", i, 0x70000001u + i, (unsigned long long)s_op_counts[i]);
    }
    fprintf(stderr, "==========================\n");
}

/* Native override for sub_1002CD34: 3D point clip outcode with dynamic widescreen X bounds */
bool hook_frustum_outcode3d(Cpu *cpu) {
    if (!g_cfg.hd_renderer || !g_cfg.widescreen || !gl_renderer_is_ready()) return false;
    uint32_t cam = cpu->r[0];
    uint32_t pt  = cpu->r[1];

    float pl, pr;
    gl_renderer_get_proj_x(&pl, &pr);
    /* Expand X clip bounds to cover full live window aspect + small margin to prevent edge pop-in */
    int32_t min_x = (int32_t)((pl - 48.0f) * 4096.0f);
    int32_t max_x = (int32_t)((pr + 48.0f) * 4096.0f);
    int32_t min_y = (int32_t)mem_r32(cam + 0x158u);
    int32_t max_y = (int32_t)mem_r32(cam + 0x150u);
    int32_t near_z = (int32_t)mem_r32(cam + 0x15Cu);
    int32_t far_z  = (int32_t)mem_r32(cam + 0x160u);
    if (g_cfg.hd_fog) {
        far_z = far_z + (far_z >> 2) + (far_z >> 3); /* 1.375x: clip strictly past 100% fog */
    }

    int32_t x = (int32_t)mem_r32(pt + 0x00u);
    int32_t y = (int32_t)mem_r32(pt + 0x04u);
    int32_t z = (int32_t)mem_r32(pt + 0x0Cu);

    uint32_t code = 0;
    if (y < min_y)      code |= 0x08u;
    else if (y > max_y) code |= 0x04u;
    if (x < min_x)      code |= 0x02u;
    else if (x > max_x) code |= 0x01u;
    if (z > far_z)      code |= 0x20u;
    if (z < near_z)     code |= 0x10u;

    cpu->r[0] = code;
    return true;
}

/* Native override for sub_1002CDB8: 2D point clip outcode with dynamic widescreen X bounds */
bool hook_frustum_outcode2d(Cpu *cpu) {
    if (!g_cfg.hd_renderer || !g_cfg.widescreen || !gl_renderer_is_ready()) return false;
    uint32_t cam = cpu->r[0];
    uint32_t px  = cpu->r[1];
    uint32_t py  = cpu->r[2];

    float pl, pr;
    gl_renderer_get_proj_x(&pl, &pr);
    int32_t min_x = (int32_t)((pl - 48.0f) * 4096.0f);
    int32_t max_x = (int32_t)((pr + 48.0f) * 4096.0f);
    int32_t min_y = (int32_t)mem_r32(cam + 0x158u);
    int32_t max_y = (int32_t)mem_r32(cam + 0x150u);

    int32_t x = (int32_t)mem_r32(px);
    int32_t y = (int32_t)mem_r32(py);

    uint32_t code = 0;
    if (y < min_y)      code |= 0x08u;
    else if (y > max_y) code |= 0x04u;
    if (x < min_x)      code |= 0x02u;
    else if (x > max_x) code |= 0x01u;

    cpu->r[0] = code;
    return true;
}

bool hook_render_display_list(Cpu *cpu) {
    uint32_t rend = cpu->r[0];

    if (g_cfg.dump_dl_stats) {
        uint32_t cm = mem_r32(rend + 0x2A4u);
        uint32_t fm = mem_r32(rend + 0x29Cu);
        if (cm < 8) s_clear_counts[cm]++;
        if (fm < 8) s_fade_counts[fm]++;
        if (mem_r32(rend + 0x28Cu)) s_bg_cb_count++;
        uint32_t list = mem_r32(rend + 0x240u);
        while (list) {
            uint32_t pkt = mem_r32(list);
            if (!pkt) break;
            list += 4;
            uint32_t op_raw = mem_r32(pkt + 4);
            uint32_t op = op_raw - 0x70000001u;
            if (op < 28) {
                s_op_counts[op]++;
                uint32_t pay = pkt + 8;
                switch (op) {
                    case 0: case 2: case 5: case 8: case 11: case 15: case 16:
                        record_vert(pay); record_vert(pay + 20); break;
                    case 1: case 3: case 6: case 9: case 12: case 13:
                        record_vert(pay); record_vert(pay + 20); record_vert(pay + 40); break;
                    case 14:
                        record_vert(pay); break;
                    case 17:
                        for (int k = 0; k < 4; k++) record_vert(pay + k * 20);
                        break;
                    case 21:
                        for (int k = 0; k < 6; k++) record_vert(pay + k * 20);
                        break;
                    case 27:
                        s_sprite_flags_seen |= mem_r8(pay + 0x18);
                        break;
                    default: break;
                }
            }
        }
    }

    if (g_cfg.hd_renderer && gl_renderer_is_ready()) {
        return gl_renderer_render_display_list(cpu, rend);
    }

    /* Fall through to original recompiled software renderer */
    g_rt.gl_frame_ready = false;
    return false;
}
