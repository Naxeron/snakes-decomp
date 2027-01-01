#ifndef SNAKES_INTERP_H
#define SNAKES_INTERP_H

#include <stdbool.h>
#include <stdint.h>
#include "cpu.h"
#include "../decomp/snakes_types.h"
#include "../decomp/snake.h"

/* Sub-frame rendering flags checked by draw-time guards & pose hooks */
extern bool  g_interp_subframe;
extern float g_interp_alpha;

/* Sub-pixel sprite offset applied by gl_renderer to scrolling menu BG sprites */
extern uint32_t g_gl_bg_spr_a;
extern uint32_t g_gl_bg_spr_b;
extern float    g_gl_sprite_subpx_x;
extern float    g_gl_sprite_subpx_y;

/* Fade & pulsing background FX captured on authoritative ticks and lerped on sub-frames */
typedef struct InterpRenderFx {
    bool  fade_active;
    bool  fade_white;
    float fade_alpha;
    bool  bg_pulse_active;
    float bg_pulse_r;
    float bg_pulse_g;
    float bg_pulse_b;
} InterpRenderFx;

/* Lifecycle & timing API */
void     interp_reset(void);
void     interp_reset_timing(void);    /* Reset clocks/springs on pause/resume while keeping latest snapshot */
bool     interp_is_active(void);       /* True in interactive high-FPS HD mode */
bool     interp_can_render(void);      /* True when interactive high-FPS has a valid snapshot */
bool     interp_has_snapshot(void);    /* True whenever a snapshot exists (incl. --gl-headless) */

void     interp_set_tick_clock(uint64_t ideal_tick_us, uint64_t period_us);
void     interp_set_tick_clock_from_timer(uint64_t ideal_tick_us, uint64_t period_us);
void     interp_set_external_clock(bool enabled);
uint32_t interp_get_timing_epoch(void);
uint64_t interp_get_period_us(void);
void     interp_record_render_fx(const InterpRenderFx *fx);
void     interp_get_subframe_fx(InterpRenderFx *out_fx);

void     interp_on_tick_end(uint32_t eng_va);
void     interp_on_arena_reset(uint32_t arena_va);
void     interp_notify_snake_rewind(uint32_t snake_va, const TVector4 *old_head, const TVector4 *new_head);
float    interp_compute_alpha(uint64_t now_us);
void     interp_render_frame(Cpu *cpu, float alpha);
void     interp_render_frame_at(Cpu *cpu, uint64_t now_us);

/* Pose & FX query hooks (used by decomp draw routines ONLY when g_interp_subframe == true) */
bool     interp_get_snake_head(const CSnake *s, TVector4 *out_pos, TVector4 *out_rot);
bool     interp_get_snake_ring(const CSnake *s, int32_t ring_slot, TVector4 *out_pos, TVector4 *out_rot, TFixed *out_scale);
bool     interp_get_snake_cam_target(const CSnake *s, TVector4 *out_pos);
bool     interp_get_snake_glow_tile(const CSnake *s, TVector4 *out_grid);
uint32_t interp_suppressed_tile_bits(int32_t side, TFixed gx, TFixed gz);
bool     interp_get_orbit_phase(const CSnakeOrbitFX *fx, float *out_phase);
bool     interp_get_menu_bg_scroll(uint32_t eng_va, int32_t *out_ix, int32_t *out_iy,
                                   float *out_fx, float *out_fy, uint32_t *out_flip);

#endif /* SNAKES_INTERP_H */
