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

/* Query current virtual viewport bounds and full-aspect (Landscape + Portrait) layout metrics */
void    gl_renderer_get_proj_x(float *out_l, float *out_r);
void    gl_renderer_get_proj_y(float *out_t, float *out_b);
void    gl_renderer_get_proj_rect(int vp_w, int vp_h,
                                  float *out_l, float *out_r,
                                  float *out_t, float *out_b);
bool    gl_widescreen_active(void);
bool    gl_full_aspect_active(void);
bool    gl_portrait_tall_active(void);
float   gl_portrait_fog_scale(void);
int32_t gl_widescreen_hud_shift(void);
int32_t gl_portrait_hud_top_shift(void);
int32_t gl_portrait_hud_bot_shift(void);
void    gl_renderer_set_clear_override(bool enable, float r, float g, float b);

/* Capture and render an entire Snakes display list (`sub_1006F980`) natively on the GPU */
bool gl_renderer_render_display_list(Cpu *cpu, uint32_t rend_addr);

/* Optional presentation viewport rectangle inside the window (top-left pixel origin).
 * Pass w <= 0 or h <= 0 to fill the entire window (default fullscreen behavior). */
void gl_renderer_set_present_rect(int x, int y, int w, int h);

/* Present either the HD MSAA FBO or the fallback 176x208 software screen_rgba to the default framebuffer */
void gl_renderer_present(int win_w, int win_h, const uint32_t *sw_rgba, bool use_gl_frame);

/* Native 2D pixel-space GL drawing primitives for in-game touch controls (Snakes visual language) */
void gl_ui_begin(int win_w, int win_h);
void gl_ui_end(void);
float gl_ui_virt_scale(int win_w, int win_h);
void gl_ui_fill_poly(const float *xy, int count, float r, float g, float b, float a, bool cyber_sheen);
void gl_ui_stroke_poly(const float *xy, int count, float thickness, float r, float g, float b, float a);
void gl_ui_stroke_polyline(const float *xy, int count, float thickness, float r, float g, float b, float a);
void gl_ui_fill_rect(float x0, float y0, float x1, float y1, float r, float g, float b, float a);
void gl_ui_line(float x0, float y0, float x1, float y1, float thickness, float r, float g, float b, float a);
void gl_ui_radial_glow(float cx, float cy, float radius, float r, float g, float b, float a);
void gl_ui_gradient_rect_h(float x0, float y0, float x1, float y1,
                           float r, float g, float b, float a_left, float a_right);
void gl_ui_text_centered(const char *ascii, float cx, float cy, float px_height,
                         float r, float g, float b, float a);

/* Save the current resolved HD OpenGL framebuffer (or default screen framebuffer) to a PPM file */
bool gl_renderer_dump_ppm(const char *path);
bool gl_renderer_dump_window_ppm(int w, int h, const char *path);

#endif /* SNAKES_GL_RENDERER_H */
