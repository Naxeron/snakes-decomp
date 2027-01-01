#ifndef SNAKES_GL_RENDERER_H
#define SNAKES_GL_RENDERER_H

#include <stdbool.h>
#include <stdint.h>
#include <SDL3/SDL.h>
#include "../runtime/cpu.h"

/* Initialize OpenGL 3.3 Core / GLES 3.0 HD renderer (attached to an active SDL_GLContext) */
bool gl_renderer_init(int fb_w, int fb_h);
void gl_renderer_shutdown(void);
void gl_renderer_on_context_lost(void);
void gl_renderer_resize(int fb_w, int fb_h);
bool gl_renderer_is_ready(void);
bool gl_renderer_verify_context(void);
bool gl_renderer_has_valid_frame(void);

/* Query current horizontal virtual viewport bounds and widescreen layout metrics */
void    gl_renderer_get_proj_x(float *out_l, float *out_r);
bool    gl_widescreen_active(void);
int32_t gl_widescreen_hud_shift(void);
void    gl_renderer_set_clear_override(bool enable, float r, float g, float b);

/* Capture and render an entire Snakes display list (`sub_1006F980`) natively on the GPU */
bool gl_renderer_render_display_list(Cpu *cpu, uint32_t rend_addr);

/* Optional presentation viewport rectangle inside the window (top-left pixel origin).
 * Pass w <= 0 or h <= 0 to fill the entire window (default desktop & landscape behavior). */
void gl_renderer_set_present_rect(int x, int y, int w, int h);

/* Present either the HD MSAA FBO or the fallback 176x208 software screen_rgba to the default framebuffer */
void gl_renderer_present(int win_w, int win_h, const uint32_t *sw_rgba, bool use_gl_frame);

/* 2D UI overlay drawing helpers (used by native in-game Options inside gl_renderer_present) */
void gl_ui_begin(int vp_x, int vp_y_gl, int vp_w, int vp_h,
                 float *out_l, float *out_r, float *out_t, float *out_b);
void gl_ui_end(void);
void gl_ui_set_scissor(bool enable, float vx0, float vy0, float vx1, float vy1);
void gl_ui_fill_rect(float x0, float y0, float x1, float y1, float r, float g, float b, float a);
void gl_ui_line(float x0, float y0, float x1, float y1, float r, float g, float b, float a, float width);
void gl_ui_hex_bar(float x0, float y0, float x1, float y1, float chamfer,
                   float r_top, float g_top, float b_top,
                   float r_bot, float g_bot, float b_bot, float a,
                   float br, float bg, float bb, float ba, float border_w, bool with_rails);
void gl_ui_panel(float x0, float y0, float x1, float y1, float bevel,
                 float r_top, float g_top, float b_top,
                 float r_bot, float g_bot, float b_bot, float a,
                 float br, float bg, float bb, float ba, float border_w);
void gl_ui_text(const char *ascii, float x, float y, float w, float h,
                int style, int align, float scale,
                float r, float g, float b, float a);

/* Save the current resolved HD OpenGL framebuffer (or default screen framebuffer) to a PPM file */
bool gl_renderer_dump_ppm(const char *path);
bool gl_renderer_dump_window_ppm(int w, int h, const char *path);

#endif /* SNAKES_GL_RENDERER_H */
