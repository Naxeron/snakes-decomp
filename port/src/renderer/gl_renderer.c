#include "gl_renderer.h"
#include "gl_procs.h"
#include "gl_shaders.h"
#include "gl_sprites.h"
#include "gl_text.h"
#include "gl_gpu3d.h"
#include "../runtime/mem.h"
#include "../runtime/hle.h"
#include "../runtime/hooks.h"
#include "../runtime/font.h"
#include "../runtime/i18n.h"
#include "../runtime/interp.h"
#include "../platform/android_bridge.h"
#include "../platform/touch_controls.h"
#include "../platform/pc_send_game.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ================= OpenGL 3.3 Core / ES 3.0 Proc Loader ================= */
#ifndef SNAKES_GLES3
#define SNAKES_DEF_GL(type, name) type p_##name = NULL;
SNAKES_GL_FUNCS(SNAKES_DEF_GL)
#undef SNAKES_DEF_GL

bool gl_procs_load(void) {
#define SNAKES_LOAD_GL(type, name) \
    p_##name = (type)SDL_GL_GetProcAddress(#name); \
    if (!p_##name) { GL_LOG("[GL] missing proc: %s\n", #name); return false; }
    SNAKES_GL_FUNCS(SNAKES_LOAD_GL)
#undef SNAKES_LOAD_GL
    return true;
}
#else
bool gl_procs_load(void) {
    return true;
}
#endif

/* ================= Quad-Buffered Streaming VBOs & Shared Quad EBO ================= */
#define RING_SLOTS    4
#define MAX_QUAD_EBO  32768u

typedef struct Tex2DVert {
    float x, y;
    float u, v;
    float r, g, b, a;
} Tex2DVert;

#define MAX_U2D_BATCH 32768u
#define MAX_T2D_QUADS 8192u
#define MAX_T2D_SPANS 256u

typedef struct T2DSpan {
    GLuint   tex;
    int      mode;
    uint32_t first_quad;
    uint32_t num_quads;
} T2DSpan;

static Gpu2DVert s_u2d_cpu[MAX_U2D_BATCH];
static uint32_t  s_u2d_cpu_cnt = 0;

static Tex2DVert s_t2d_cpu[MAX_T2D_QUADS * 4u];
static uint32_t  s_t2d_cpu_quads = 0;
static T2DSpan   s_t2d_spans[MAX_T2D_SPANS];
static uint32_t  s_t2d_span_cnt  = 0;

static Gpu3DVert *s_dyn_m_stage     = NULL;
static uint32_t   s_dyn_m_stage_cap = 0;

/* Active viewport & projection for 2D batching */
static int   s_cur_vp_x = 0, s_cur_vp_y = 0, s_cur_vp_w = 1280, s_cur_vp_h = 720;
static float s_proj_l = 0.0f, s_proj_r = 176.0f, s_proj_t = 0.0f, s_proj_b = 208.0f;

/* ================= Renderer State ================= */
static bool      s_ready = false;
static bool      s_has_valid_gl_frame = false;
static bool      s_checked_err = false;
static int       s_fb_w = 1280, s_fb_h = 720;
static int       s_msaa_samples = 4;
static int       s_requested_msaa = 4;

static GlShaders s_sh;

/* Shared static quad EBO & fullscreen quad */
static GLuint    s_ebo_quad = 0;
static GLuint    s_vao_fs = 0, s_vbo_fs = 0;

/* 3D ring buffers */
static int       s_ring_3d = 0;
static GLuint    s_vao_m3d[RING_SLOTS], s_vbo_m3d[RING_SLOTS];
static uint32_t  s_cap_m3d[RING_SLOTS];
static GLuint    s_vao_l3d[RING_SLOTS], s_vbo_l3d[RING_SLOTS];
static uint32_t  s_cap_l3d[RING_SLOTS];
static GLuint    s_vao_p3d[RING_SLOTS], s_vbo_p3d[RING_SLOTS];
static uint32_t  s_cap_p3d[RING_SLOTS];

/* Persistent VRAM-cached arena buffers (uploaded only when g_gpu3d.arena_version changes) */
static GLuint    s_vao_arena_m = 0, s_vbo_arena_m = 0;
static uint32_t  s_cap_arena_m = 0;
static uint32_t  s_arena_base_m[3] = { 0, 0, 0 };
static GLuint    s_vao_arena_l = 0, s_vbo_arena_l = 0;
static uint32_t  s_cap_arena_l = 0;
static uint64_t  s_uploaded_arena_ver = 0;

/* 2D ring buffers (append cursor per slot avoids mid-frame GPU stalls) */
static int       s_ring_2d = 0;
static GLuint    s_vao_u2d[RING_SLOTS], s_vbo_u2d[RING_SLOTS];
static uint32_t  s_cap_u2d[RING_SLOTS], s_used_u2d[RING_SLOTS];
static GLuint    s_vao_t2d[RING_SLOTS], s_vbo_t2d[RING_SLOTS];
static uint32_t  s_cap_t2d[RING_SLOTS], s_used_t2d_quads[RING_SLOTS];

/* Framebuffers: HD MSAA + Resolve, Bloom dual-scale, Retro 176x208, Lazy Headless Dump */
static GLuint    s_fbo_msaa = 0, s_rbo_color = 0, s_rbo_depth = 0;
static GLuint    s_fbo_resolve = 0, s_tex_resolve = 0;
static GLuint    s_bloom_fbo[2] = { 0, 0 }, s_bloom_tex[2] = { 0, 0 };
static int       s_bloom_w = 0, s_bloom_h = 0;
static GLuint    s_bloom2_fbo[2] = { 0, 0 }, s_bloom2_tex[2] = { 0, 0 };
static int       s_bloom2_w = 0, s_bloom2_h = 0;

static GLuint    s_fbo_retro = 0, s_tex_retro = 0, s_rbo_retro_depth = 0;
static GLuint    s_fbo_dump = 0, s_tex_dump = 0;
static int       s_dump_w = 0, s_dump_h = 0;

/* Latest rendered frame composite metadata (reused on present & dump_ppm) */
static bool           s_frame_is_retro  = false;
static bool           s_frame_uses_fbo  = false;
static float          s_frame_bloom_w1  = 0.0f;
static float          s_frame_bloom_w2  = 0.0f;
static float          s_frame_clear_r   = 0.0f, s_frame_clear_g = 0.0f, s_frame_clear_b = 0.0f;
static uint32_t       s_frame_lut_black = 0u;
static InterpRenderFx s_frame_fx;
static uint64_t       s_last_gl_render_us = 0;
static float          s_trail_accum_ticks = 0.0f;

/* High-precision FPS HUD counter (accurate past 10,000+ FPS) */
static uint64_t s_fps_win_start_ns = 0;
static uint32_t s_fps_win_frames   = 0;
static char     s_fps_label[32]    = "";

static int   s_present_x = 0, s_present_y = 0, s_present_w = 0, s_present_h = 0;
static bool  s_clear_override = false;
static float s_clear_ovr_r = 0.0f, s_clear_ovr_g = 0.0f, s_clear_ovr_b = 0.0f;

/* ================= Helpers ================= */

static inline void unpack_4k(uint32_t c, float *r, float *g, float *b) {
    *r = (float)((c >> 8) & 0xFu) * (1.0f / 15.0f);
    *g = (float)((c >> 4) & 0xFu) * (1.0f / 15.0f);
    *b = (float)(c & 0xFu) * (1.0f / 15.0f);
}

static void update_projection_for(int w, int h) {
    const float orig_aspect = (float)SCREEN_W / (float)SCREEN_H;
    float aspect = (float)w / (float)(h > 0 ? h : 1);
    if (aspect >= orig_aspect) {
        float half_w = aspect * (float)SCREEN_H * 0.5f;
        s_proj_l = 88.0f - half_w;
        s_proj_r = 88.0f + half_w;
        s_proj_t = 0.0f;
        s_proj_b = (float)SCREEN_H;
    } else {
        float half_h = ((float)SCREEN_W / (aspect > 0.01f ? aspect : 0.01f)) * 0.5f;
        s_proj_l = 0.0f;
        s_proj_r = (float)SCREEN_W;
        s_proj_t = 104.0f - half_h;
        s_proj_b = 104.0f + half_h;
    }
}

void gl_renderer_get_proj_x(float *out_l, float *out_r) {
    if (out_l) *out_l = s_proj_l;
    if (out_r) *out_r = s_proj_r;
}

void gl_renderer_get_proj_y(float *out_t, float *out_b) {
    if (out_t) *out_t = s_proj_t;
    if (out_b) *out_b = s_proj_b;
}

void gl_renderer_get_proj_rect(int vp_w, int vp_h,
                               float *out_l, float *out_r,
                               float *out_t, float *out_b) {
    const float orig_aspect = (float)SCREEN_W / (float)SCREEN_H;
    float aspect = (vp_w > 0 && vp_h > 0) ? ((float)vp_w / (float)vp_h) : orig_aspect;
    float l, r, t, b;
    if (aspect >= orig_aspect) {
        float half_w = aspect * (float)SCREEN_H * 0.5f;
        l = 88.0f - half_w;
        r = 88.0f + half_w;
        t = 0.0f;
        b = (float)SCREEN_H;
    } else {
        float half_h = ((float)SCREEN_W / (aspect > 0.01f ? aspect : 0.01f)) * 0.5f;
        l = 0.0f;
        r = (float)SCREEN_W;
        t = 104.0f - half_h;
        b = 104.0f + half_h;
    }
    if (out_l) *out_l = l;
    if (out_r) *out_r = r;
    if (out_t) *out_t = t;
    if (out_b) *out_b = b;
}

bool gl_widescreen_active(void) {
    return s_ready && g_cfg.hd_renderer && g_cfg.widescreen && (s_proj_l < -1.0f);
}

bool gl_portrait_tall_active(void) {
    return s_ready && g_cfg.hd_renderer && g_cfg.widescreen && (s_proj_t < -1.0f);
}

float gl_portrait_fog_scale(void) {
    if (!gl_portrait_tall_active()) return 1.0f;
    float virt_h = s_proj_b - s_proj_t;
    float ratio  = virt_h / (float)SCREEN_H;
    if (ratio < 1.0f) return 1.0f;
    if (ratio > 2.25f) ratio = 2.25f;
    return ratio;
}

bool gl_full_aspect_active(void) {
    return s_ready && g_cfg.hd_renderer && g_cfg.widescreen &&
           (s_proj_l < -1.0f || s_proj_t < -1.0f);
}

int32_t gl_widescreen_hud_shift(void) {
    if (!gl_widescreen_active()) return 0;
    if (touch_controls_is_gameplay_visible(s_fb_w, s_fb_h)) return 0;
    float extra = -s_proj_l;
    if (extra <= 1.0f) return 0;
    float shift = extra * 0.78f;
    if (shift > 180.0f) shift = 180.0f;
    return (int32_t)lroundf(shift);
}

int32_t gl_portrait_hud_top_shift(void) {
    if (!gl_portrait_tall_active() || s_fb_w <= 0 || s_fb_h <= 0) return 0;
    float px_per_virt = (float)s_fb_w / (float)SCREEN_W;
    if (px_per_virt < 0.1f) return 0;
    float res_top = touch_controls_get_reserved_top_px(s_fb_w, s_fb_h);
    if (res_top <= 0.0f) {
        AndroidSafeInsets ins;
        android_bridge_get_safe_insets(&ins);
        float dens = (ins.density > 0.5f) ? ins.density : ((float)s_fb_w / 390.0f);
        if (dens < 1.0f) dens = 1.0f;
        res_top = (float)ins.top + 8.0f * dens;
    }
    float target_y = s_proj_t + (res_top / px_per_virt) + 2.0f;
    int32_t shift = (int32_t)lroundf(target_y - 3.0f);
    int32_t min_shift = (int32_t)ceilf(s_proj_t);
    if (shift > 0) shift = 0;
    if (shift < min_shift) shift = min_shift;
    return shift;
}

int32_t gl_portrait_hud_bot_shift(void) {
    if (!gl_portrait_tall_active() || s_fb_w <= 0 || s_fb_h <= 0) return 0;
    float px_per_virt = (float)s_fb_w / (float)SCREEN_W;
    if (px_per_virt < 0.1f) return 0;
    float res_bot = touch_controls_get_reserved_bottom_px(s_fb_w, s_fb_h);
    if (res_bot <= 0.0f) {
        AndroidSafeInsets ins;
        android_bridge_get_safe_insets(&ins);
        float dens = (ins.density > 0.5f) ? ins.density : ((float)s_fb_w / 390.0f);
        if (dens < 1.0f) dens = 1.0f;
        res_bot = (float)ins.bottom + 10.0f * dens;
    }
    float target_bot = s_proj_b - (res_bot / px_per_virt) - 4.0f;
    int32_t shift = (int32_t)lroundf(target_bot - 204.0f);
    if (shift < -32) shift = -32;
    if (shift > 140) shift = 140;
    return shift;
}

void gl_renderer_set_clear_override(bool enable, float r, float g, float b) {
    s_clear_override = enable;
    s_clear_ovr_r = r;
    s_clear_ovr_g = g;
    s_clear_ovr_b = b;
}

void gl_renderer_set_present_rect(int x, int y, int w, int h) {
    if (w > 0 && h > 0) {
        s_present_x = x; s_present_y = y; s_present_w = w; s_present_h = h;
    } else {
        s_present_x = s_present_y = s_present_w = s_present_h = 0;
    }
}

/* ================= Scissor Helpers (Viewport-Relative) ================= */

static void apply_base_scissor_cur(bool allow_widescreen) {
    if (allow_widescreen && g_cfg.widescreen) {
        glDisable(GL_SCISSOR_TEST);
        return;
    }
    const float orig_aspect = (float)SCREEN_W / (float)SCREEN_H;
    float aspect = (float)s_cur_vp_w / (float)(s_cur_vp_h > 0 ? s_cur_vp_h : 1);
    if (aspect < orig_aspect - 0.002f) {
        float scale = (float)s_cur_vp_w / (float)SCREEN_W;
        int h = (int)roundf((float)SCREEN_H * scale);
        int y = (s_cur_vp_h - h) / 2;
        if (y < 0) { y = 0; h = s_cur_vp_h; }
        glEnable(GL_SCISSOR_TEST);
        glScissor(s_cur_vp_x, s_cur_vp_y + y, s_cur_vp_w, h);
    } else {
        float scale = (float)s_cur_vp_h / (float)SCREEN_H;
        int w = (int)roundf((float)SCREEN_W * scale);
        int x = (s_cur_vp_w - w) / 2;
        if (x < 0) { x = 0; w = s_cur_vp_w; }
        glEnable(GL_SCISSOR_TEST);
        glScissor(s_cur_vp_x + x, s_cur_vp_y, w, s_cur_vp_h);
    }
}

static void apply_virt_scissor_cur(float vx0, float vy0, float vx1, float vy1) {
    float span_x = s_proj_r - s_proj_l;
    float span_y = s_proj_b - s_proj_t;
    if (span_x <= 1e-4f || span_y <= 1e-4f) return;
    float scale_x = (float)s_cur_vp_w / span_x;
    float scale_y = (float)s_cur_vp_h / span_y;
    int sx0 = (int)floorf((vx0 - s_proj_l) * scale_x);
    int sx1 = (int)ceilf((vx1 - s_proj_l) * scale_x);
    int sy_top = (int)floorf((vy0 - s_proj_t) * scale_y);
    int sy_bot = (int)ceilf((vy1 - s_proj_t) * scale_y);
    int gl_y = s_cur_vp_y + (s_cur_vp_h - sy_bot);
    int gl_h = sy_bot - sy_top;
    int gl_w = sx1 - sx0;
    if (gl_w < 0) gl_w = 0;
    if (gl_h < 0) gl_h = 0;
    glEnable(GL_SCISSOR_TEST);
    glScissor(s_cur_vp_x + sx0, gl_y, gl_w, gl_h);
}

/* ================= Ring-Buffered 2D Batching (UI2D & TEX2D) ================= */

static void ring2d_advance(void) {
    s_ring_2d = (s_ring_2d + 1) & (RING_SLOTS - 1);
    s_used_u2d[s_ring_2d] = 0;
    s_used_t2d_quads[s_ring_2d] = 0;
}

static void u2d_flush(void) {
    if (s_u2d_cpu_cnt == 0) return;

    int slot = s_ring_2d;
    uint32_t cnt = s_u2d_cpu_cnt;
    uint32_t start = s_used_u2d[slot];
    if (start + cnt > s_cap_u2d[slot]) {
        uint32_t ncap = s_cap_u2d[slot] ? s_cap_u2d[slot] : 4096u;
        while (ncap < cnt) ncap *= 2u;
        if (ncap > 65536u && start > 0) {
            /* Wrap/orphan current buffer instead of growing indefinitely */
            ncap = s_cap_u2d[slot];
            if (ncap < cnt) ncap = cnt;
        }
        p_glBindBuffer(GL_ARRAY_BUFFER, s_vbo_u2d[slot]);
        p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(ncap * sizeof(Gpu2DVert)), NULL, GL_STREAM_DRAW);
        s_cap_u2d[slot] = ncap;
        start = 0;
    }

    p_glUseProgram(s_sh.prog_ui2d);
    p_glUniform4f(s_sh.u2d_proj, s_proj_l, s_proj_r, s_proj_t, s_proj_b);
    p_glUniform1f(s_sh.u2d_hd_shaders, (g_cfg.hd_renderer && g_cfg.hd_shaders) ? 1.0f : 0.0f);

    p_glBindVertexArray(s_vao_u2d[slot]);
    p_glBindBuffer(GL_ARRAY_BUFFER, s_vbo_u2d[slot]);
    p_glBufferSubData(GL_ARRAY_BUFFER,
                      (GLintptr)(start * sizeof(Gpu2DVert)),
                      (GLsizeiptr)(cnt * sizeof(Gpu2DVert)),
                      s_u2d_cpu);
    glDrawArrays(GL_TRIANGLES, (GLint)start, (GLsizei)cnt);

    s_used_u2d[slot] = start + cnt;
    s_u2d_cpu_cnt = 0;
}

static void t2d_flush(void) {
    if (s_t2d_cpu_quads == 0 || s_t2d_span_cnt == 0) {
        s_t2d_cpu_quads = 0;
        s_t2d_span_cnt  = 0;
        return;
    }

    int slot = s_ring_2d;
    uint32_t nq = s_t2d_cpu_quads;
    if (nq > MAX_QUAD_EBO) nq = MAX_QUAD_EBO;

    uint32_t first_q = s_used_t2d_quads[slot];
    if (first_q + nq > s_cap_t2d[slot]) {
        uint32_t ncap = s_cap_t2d[slot] ? s_cap_t2d[slot] : 2048u;
        while (ncap < nq) ncap *= 2u;
        if (ncap > MAX_QUAD_EBO) ncap = MAX_QUAD_EBO;
        p_glBindBuffer(GL_ARRAY_BUFFER, s_vbo_t2d[slot]);
        p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(ncap * 4u * sizeof(Tex2DVert)), NULL, GL_STREAM_DRAW);
        s_cap_t2d[slot] = ncap;
        first_q = 0;
    }

    /* Bind shader/VAO and upload ALL accumulated 2D sprite/text spans in a single glBufferSubData */
    p_glUseProgram(s_sh.prog_tex2d);
    p_glUniform4f(s_sh.t2d_proj, s_proj_l, s_proj_r, s_proj_t, s_proj_b);
    p_glActiveTexture(GL_TEXTURE0);

    p_glBindVertexArray(s_vao_t2d[slot]);
    p_glBindBuffer(GL_ARRAY_BUFFER, s_vbo_t2d[slot]);
    p_glBufferSubData(GL_ARRAY_BUFFER,
                      (GLintptr)(first_q * 4u * sizeof(Tex2DVert)),
                      (GLsizeiptr)(nq * 4u * sizeof(Tex2DVert)),
                      s_t2d_cpu);

    GLuint last_tex = 0;
    int last_mode   = -999;
    int last_filter = -999;
    int base_spr_filter = 0;
    if (g_cfg.hd_renderer) {
        if (g_cfg.hd_sprites == SPRITE_MODE_SMOOTH || g_cfg.hd_sprites == SPRITE_MODE_MMPX)
            base_spr_filter = 1;
        else if (g_cfg.hd_sprites == SPRITE_MODE_BICUBIC)
            base_spr_filter = 4;
        else if (g_cfg.hd_sprites == SPRITE_MODE_JINC)
            base_spr_filter = 5;
    }

    for (uint32_t si = 0; si < s_t2d_span_cnt; si++) {
        const T2DSpan *sp = &s_t2d_spans[si];
        if (sp->first_quad >= nq) break;
        uint32_t draw_q = sp->num_quads;
        if (sp->first_quad + draw_q > nq) draw_q = nq - sp->first_quad;
        if (draw_q == 0) continue;

        if (sp->mode != last_mode) {
            p_glUniform1i(s_sh.t2d_mode, sp->mode);
            last_mode = sp->mode;
        }
        int spr_filter = (sp->mode != 3) ? base_spr_filter : 0;
        if (spr_filter != last_filter) {
            p_glUniform1i(s_sh.t2d_filter, spr_filter);
            last_filter = spr_filter;
        }
        if (sp->tex != last_tex) {
            glBindTexture(GL_TEXTURE_2D, sp->tex);
            last_tex = sp->tex;
        }
        glDrawElements(GL_TRIANGLES, (GLsizei)(draw_q * 6u), GL_UNSIGNED_INT,
                       (void *)(uintptr_t)((first_q + sp->first_quad) * 6u * sizeof(uint32_t)));
    }

    s_used_t2d_quads[slot] = first_q + nq;
    s_t2d_cpu_quads = 0;
    s_t2d_span_cnt  = 0;
}

static inline void flush_all_2d(void) {
    u2d_flush();
    t2d_flush();
}

static inline void u2d_push_tri(Gpu2DVert a, Gpu2DVert b, Gpu2DVert c) {
    if (s_t2d_cpu_quads > 0) t2d_flush();
    if (s_u2d_cpu_cnt + 3u > MAX_U2D_BATCH) u2d_flush();
    s_u2d_cpu[s_u2d_cpu_cnt++] = a;
    s_u2d_cpu[s_u2d_cpu_cnt++] = b;
    s_u2d_cpu[s_u2d_cpu_cnt++] = c;
}

static inline void u2d_push_verts(const Gpu2DVert *verts, uint32_t cnt) {
    if (s_t2d_cpu_quads > 0) t2d_flush();
    while (cnt > 0) {
        uint32_t avail = MAX_U2D_BATCH - s_u2d_cpu_cnt;
        if (avail < 3u) {
            u2d_flush();
            avail = MAX_U2D_BATCH;
        }
        uint32_t chunk = (cnt <= avail) ? cnt : (avail - (avail % 3u));
        memcpy(&s_u2d_cpu[s_u2d_cpu_cnt], verts, (size_t)chunk * sizeof(Gpu2DVert));
        s_u2d_cpu_cnt += chunk;
        verts += chunk;
        cnt   -= chunk;
    }
}

static void u2d_push_line(float x0, float y0, float x1, float y1, float thickness,
                          float r, float g, float b, float a) {
    float dx = x1 - x0, dy = y1 - y0;
    float len = sqrtf(dx * dx + dy * dy);
    float half_t = thickness * 0.5f;
    float nx, ny;
    if (len < 1e-4f) {
        nx = half_t; ny = 0.0f;
        x0 -= half_t; x1 += half_t;
    } else {
        nx = (-dy / len) * half_t;
        ny = ( dx / len) * half_t;
    }
    Gpu2DVert v0 = { x0 - nx, y0 - ny, r, g, b, a, 0.0f, 0.0f, 0.0f };
    Gpu2DVert v1 = { x0 + nx, y0 + ny, r, g, b, a, 0.0f, 0.0f, 0.0f };
    Gpu2DVert v2 = { x1 + nx, y1 + ny, r, g, b, a, 0.0f, 0.0f, 0.0f };
    Gpu2DVert v3 = { x1 - nx, y1 - ny, r, g, b, a, 0.0f, 0.0f, 0.0f };
    u2d_push_tri(v0, v1, v2);
    u2d_push_tri(v0, v2, v3);
}

static inline void t2d_push_quad(GLuint tex, int mode,
                                 float x0, float y0, float x1, float y1,
                                 float u0, float v0, float u1, float v1,
                                 float r, float g, float b, float a) {
    if (s_u2d_cpu_cnt > 0) u2d_flush();
    bool can_merge = (s_t2d_span_cnt > 0 &&
                      s_t2d_spans[s_t2d_span_cnt - 1u].tex == tex &&
                      s_t2d_spans[s_t2d_span_cnt - 1u].mode == mode);
    if (s_t2d_cpu_quads >= MAX_T2D_QUADS || (!can_merge && s_t2d_span_cnt >= MAX_T2D_SPANS)) {
        t2d_flush();
        can_merge = false;
    }
    if (can_merge) {
        s_t2d_spans[s_t2d_span_cnt - 1u].num_quads++;
    } else {
        s_t2d_spans[s_t2d_span_cnt++] = (T2DSpan){ tex, mode, s_t2d_cpu_quads, 1u };
    }
    Tex2DVert *v = &s_t2d_cpu[s_t2d_cpu_quads * 4u];
    v[0] = (Tex2DVert){ x0, y0, u0, v0, r, g, b, a };
    v[1] = (Tex2DVert){ x1, y0, u1, v0, r, g, b, a };
    v[2] = (Tex2DVert){ x1, y1, u1, v1, r, g, b, a };
    v[3] = (Tex2DVert){ x0, y1, u0, v1, r, g, b, a };
    s_t2d_cpu_quads++;
}

/* ================= FBO Creation & Management ================= */

static int sanitize_msaa_req(int req) {
    if (req <= 0) return 0;
    if (req <= 2) return 2;
    return 4;
}

static void destroy_bloom_fbos(void) {
    for (int i = 0; i < 2; i++) {
        if (s_bloom_fbo[i])  { p_glDeleteFramebuffers(1, &s_bloom_fbo[i]);  s_bloom_fbo[i] = 0; }
        if (s_bloom_tex[i])  { glDeleteTextures(1, &s_bloom_tex[i]);        s_bloom_tex[i] = 0; }
        if (s_bloom2_fbo[i]) { p_glDeleteFramebuffers(1, &s_bloom2_fbo[i]); s_bloom2_fbo[i] = 0; }
        if (s_bloom2_tex[i]) { glDeleteTextures(1, &s_bloom2_tex[i]);       s_bloom2_tex[i] = 0; }
    }
    s_bloom_w = s_bloom_h = s_bloom2_w = s_bloom2_h = 0;
}

static void destroy_dump_fbo(void) {
    if (s_fbo_dump) { p_glDeleteFramebuffers(1, &s_fbo_dump); s_fbo_dump = 0; }
    if (s_tex_dump) { glDeleteTextures(1, &s_tex_dump);       s_tex_dump = 0; }
    s_dump_w = s_dump_h = 0;
}

static bool create_bloom_pair(GLuint fbos[2], GLuint texs[2], int bw, int bh) {
    for (int i = 0; i < 2; i++) {
        glGenTextures(1, &texs[i]);
        glBindTexture(GL_TEXTURE_2D, texs[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, bw, bh, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        p_glGenFramebuffers(1, &fbos[i]);
        p_glBindFramebuffer(GL_FRAMEBUFFER, fbos[i]);
        p_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texs[i], 0);
        if (p_glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            return false;
        }
    }
    return true;
}

static void create_bloom_fbos(int w, int h) {
    destroy_bloom_fbos();
    int bw = w / 4, bh = h / 4;
    if (bw < 2) bw = 2;
    if (bh < 2) bh = 2;
    if (!create_bloom_pair(s_bloom_fbo, s_bloom_tex, bw, bh)) {
        destroy_bloom_fbos();
        return;
    }
    s_bloom_w = bw; s_bloom_h = bh;

    int bw2 = bw / 2, bh2 = bh / 2;
    if (bw2 < 2) bw2 = 2;
    if (bh2 < 2) bh2 = 2;
    if (create_bloom_pair(s_bloom2_fbo, s_bloom2_tex, bw2, bh2)) {
        s_bloom2_w = bw2; s_bloom2_h = bh2;
    } else {
        for (int i = 0; i < 2; i++) {
            if (s_bloom2_fbo[i]) { p_glDeleteFramebuffers(1, &s_bloom2_fbo[i]); s_bloom2_fbo[i] = 0; }
            if (s_bloom2_tex[i]) { glDeleteTextures(1, &s_bloom2_tex[i]);       s_bloom2_tex[i] = 0; }
        }
    }
}

static bool create_retro_fbo(void) {
    if (s_fbo_retro)       { p_glDeleteFramebuffers(1, &s_fbo_retro);       s_fbo_retro = 0; }
    if (s_tex_retro)       { glDeleteTextures(1, &s_tex_retro);             s_tex_retro = 0; }
    if (s_rbo_retro_depth) { p_glDeleteRenderbuffers(1, &s_rbo_retro_depth); s_rbo_retro_depth = 0; }

    glGenTextures(1, &s_tex_retro);
    glBindTexture(GL_TEXTURE_2D, s_tex_retro);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, SCREEN_W, SCREEN_H, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    p_glGenFramebuffers(1, &s_fbo_retro);
    p_glBindFramebuffer(GL_FRAMEBUFFER, s_fbo_retro);
    p_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_tex_retro, 0);

    p_glGenRenderbuffers(1, &s_rbo_retro_depth);
    p_glBindRenderbuffer(GL_RENDERBUFFER, s_rbo_retro_depth);
    p_glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, SCREEN_W, SCREEN_H);
    p_glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, s_rbo_retro_depth);

    if (p_glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        p_glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, SCREEN_W, SCREEN_H);
    }
    if (p_glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return false;
    }

    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return true;
}

static bool create_fbos(int w, int h) {
    if (s_fbo_resolve && s_fbo_resolve != s_fbo_msaa) p_glDeleteFramebuffers(1, &s_fbo_resolve);
    s_fbo_resolve = 0;
    if (s_fbo_msaa)    { p_glDeleteFramebuffers(1, &s_fbo_msaa);    s_fbo_msaa = 0; }
    if (s_rbo_color)   { p_glDeleteRenderbuffers(1, &s_rbo_color);  s_rbo_color = 0; }
    if (s_rbo_depth)   { p_glDeleteRenderbuffers(1, &s_rbo_depth);  s_rbo_depth = 0; }
    if (s_tex_resolve) { glDeleteTextures(1, &s_tex_resolve);       s_tex_resolve = 0; }
    destroy_bloom_fbos();
    destroy_dump_fbo();

    s_fb_w = w > 1 ? w : 1;
    s_fb_h = h > 1 ? h : 1;
    update_projection_for(s_fb_w, s_fb_h);

    int req = sanitize_msaa_req(g_cfg.msaa_samples);
    s_requested_msaa = req;

    GLint max_s = 0;
    glGetIntegerv(GL_MAX_SAMPLES, &max_s);
    int top_s = req;
    if (top_s > max_s) top_s = (max_s >= 2) ? 2 : 0;
    if (top_s == 3) top_s = 2;
    if (top_s < 2) top_s = 0;

    int candidates[3] = { top_s, (top_s >= 4 && max_s >= 2) ? 2 : 0, 0 };
    bool ok = false;

    for (int ci = 0; ci < 3 && !ok; ci++) {
        int samples = candidates[ci];
        if (ci > 0 && samples == candidates[ci - 1]) continue;

        if (s_fbo_resolve && s_fbo_resolve != s_fbo_msaa) p_glDeleteFramebuffers(1, &s_fbo_resolve);
        s_fbo_resolve = 0;
        if (s_fbo_msaa)    { p_glDeleteFramebuffers(1, &s_fbo_msaa);    s_fbo_msaa = 0; }
        if (s_rbo_color)   { p_glDeleteRenderbuffers(1, &s_rbo_color);  s_rbo_color = 0; }
        if (s_rbo_depth)   { p_glDeleteRenderbuffers(1, &s_rbo_depth);  s_rbo_depth = 0; }
        if (s_tex_resolve) { glDeleteTextures(1, &s_tex_resolve);       s_tex_resolve = 0; }

        glGenTextures(1, &s_tex_resolve);
        glBindTexture(GL_TEXTURE_2D, s_tex_resolve);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, s_fb_w, s_fb_h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        p_glGenFramebuffers(1, &s_fbo_msaa);
        p_glBindFramebuffer(GL_FRAMEBUFFER, s_fbo_msaa);

        if (samples >= 2) {
            p_glGenRenderbuffers(1, &s_rbo_color);
            p_glBindRenderbuffer(GL_RENDERBUFFER, s_rbo_color);
            p_glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA8, s_fb_w, s_fb_h);
            p_glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, s_rbo_color);

            p_glGenRenderbuffers(1, &s_rbo_depth);
            p_glBindRenderbuffer(GL_RENDERBUFFER, s_rbo_depth);
            p_glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT24, s_fb_w, s_fb_h);
            p_glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, s_rbo_depth);

            if (p_glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) continue;

            p_glGenFramebuffers(1, &s_fbo_resolve);
            p_glBindFramebuffer(GL_FRAMEBUFFER, s_fbo_resolve);
            p_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_tex_resolve, 0);
            if (p_glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) continue;
        } else {
            /* Zero-copy 0x MSAA path: render directly into s_tex_resolve (no blit needed) */
            p_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_tex_resolve, 0);

            p_glGenRenderbuffers(1, &s_rbo_depth);
            p_glBindRenderbuffer(GL_RENDERBUFFER, s_rbo_depth);
            p_glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, s_fb_w, s_fb_h);
            p_glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, s_rbo_depth);

            if (p_glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
                p_glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, s_fb_w, s_fb_h);
            }
            if (p_glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) continue;
            s_fbo_resolve = s_fbo_msaa;
        }

        s_msaa_samples = samples;
        ok = true;
    }

    if (!ok) {
        GL_LOG("[GL] FBO creation failed for %dx%d!\n", s_fb_w, s_fb_h);
        return false;
    }

    create_bloom_fbos(s_fb_w, s_fb_h);

    p_glBindFramebuffer(GL_FRAMEBUFFER, s_fbo_msaa);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
    s_has_valid_gl_frame = false;
    return true;
}

/* ================= VAO / VBO / EBO Setup ================= */

static void setup_mesh3d_vao_attribs(void) {
    /* Compact 32-byte Gpu3DVert (OpenGL 3.3 Core & ES 3.0 compatible) */
    p_glEnableVertexAttribArray(0);
    p_glVertexAttribPointer(0, 3, GL_FLOAT,         GL_FALSE, sizeof(Gpu3DVert), (void *)offsetof(Gpu3DVert, px));
    p_glEnableVertexAttribArray(1);
    p_glVertexAttribPointer(1, 3, GL_SHORT,         GL_TRUE,  sizeof(Gpu3DVert), (void *)offsetof(Gpu3DVert, nx));
    p_glEnableVertexAttribArray(2);
    p_glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE,  sizeof(Gpu3DVert), (void *)offsetof(Gpu3DVert, r));
    p_glEnableVertexAttribArray(3);
    p_glVertexAttribPointer(3, 2, GL_SHORT,         GL_TRUE,  sizeof(Gpu3DVert), (void *)offsetof(Gpu3DVert, fx_u));
    p_glEnableVertexAttribArray(4);
    p_glVertexAttribPointer(4, 4, GL_UNSIGNED_BYTE, GL_FALSE, sizeof(Gpu3DVert), (void *)offsetof(Gpu3DVert, mat_id));
}

static void setup_line3d_vao_attribs(void) {
    p_glEnableVertexAttribArray(0);
    p_glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Gpu3DLineVert), (void *)offsetof(Gpu3DLineVert, ax));
    p_glEnableVertexAttribArray(1);
    p_glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Gpu3DLineVert), (void *)offsetof(Gpu3DLineVert, bx));
    p_glEnableVertexAttribArray(2);
    p_glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(Gpu3DLineVert), (void *)offsetof(Gpu3DLineVert, r));
    p_glEnableVertexAttribArray(3);
    p_glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, sizeof(Gpu3DLineVert), (void *)offsetof(Gpu3DLineVert, end_sel));
    p_glEnableVertexAttribArray(4);
    p_glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, sizeof(Gpu3DLineVert), (void *)offsetof(Gpu3DLineVert, fog_kind));
}

static bool init_buffers(void) {
    /* Shared static quad EBO (MAX_QUAD_EBO quads = 196,608 uint32 indices) */
    uint32_t *idx = (uint32_t *)malloc((size_t)MAX_QUAD_EBO * 6u * sizeof(uint32_t));
    if (!idx) return false;
    for (uint32_t q = 0; q < MAX_QUAD_EBO; q++) {
        uint32_t v = q * 4u;
        idx[q * 6u + 0u] = v + 0u;
        idx[q * 6u + 1u] = v + 1u;
        idx[q * 6u + 2u] = v + 2u;
        idx[q * 6u + 3u] = v + 0u;
        idx[q * 6u + 4u] = v + 2u;
        idx[q * 6u + 5u] = v + 3u;
    }
    p_glGenBuffers(1, &s_ebo_quad);
    p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s_ebo_quad);
    p_glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(MAX_QUAD_EBO * 6u * sizeof(uint32_t)), idx, GL_STATIC_DRAW);
    free(idx);

    /* Static fullscreen NDC quad */
    static const float kFsQuad[24] = {
        -1.0f, -1.0f, 0.0f, 0.0f,
         1.0f, -1.0f, 1.0f, 0.0f,
         1.0f,  1.0f, 1.0f, 1.0f,
        -1.0f, -1.0f, 0.0f, 0.0f,
         1.0f,  1.0f, 1.0f, 1.0f,
        -1.0f,  1.0f, 0.0f, 1.0f
    };
    p_glGenVertexArrays(1, &s_vao_fs);
    p_glBindVertexArray(s_vao_fs);
    p_glGenBuffers(1, &s_vbo_fs);
    p_glBindBuffer(GL_ARRAY_BUFFER, s_vbo_fs);
    p_glBufferData(GL_ARRAY_BUFFER, sizeof(kFsQuad), kFsQuad, GL_STATIC_DRAW);
    p_glEnableVertexAttribArray(0);
    p_glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void *)0);
    p_glEnableVertexAttribArray(1);
    p_glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void *)(2 * sizeof(float)));

    /* Persistent VRAM-cached arena VAOs / VBOs */
    p_glGenVertexArrays(1, &s_vao_arena_m);
    p_glBindVertexArray(s_vao_arena_m);
    p_glGenBuffers(1, &s_vbo_arena_m);
    p_glBindBuffer(GL_ARRAY_BUFFER, s_vbo_arena_m);
    s_cap_arena_m = 0;
    setup_mesh3d_vao_attribs();

    p_glGenVertexArrays(1, &s_vao_arena_l);
    p_glBindVertexArray(s_vao_arena_l);
    p_glGenBuffers(1, &s_vbo_arena_l);
    p_glBindBuffer(GL_ARRAY_BUFFER, s_vbo_arena_l);
    p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s_ebo_quad);
    s_cap_arena_l = 0;
    setup_line3d_vao_attribs();
    s_uploaded_arena_ver = 0;

    /* Quad-buffered ring VAOs & VBOs */
    for (int i = 0; i < RING_SLOTS; i++) {
        /* 3D Dynamic Mesh */
        p_glGenVertexArrays(1, &s_vao_m3d[i]);
        p_glBindVertexArray(s_vao_m3d[i]);
        p_glGenBuffers(1, &s_vbo_m3d[i]);
        p_glBindBuffer(GL_ARRAY_BUFFER, s_vbo_m3d[i]);
        s_cap_m3d[i] = 4096u;
        p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(s_cap_m3d[i] * sizeof(Gpu3DVert)), NULL, GL_STREAM_DRAW);
        setup_mesh3d_vao_attribs();

        /* 3D Dynamic AA Lines (indexed via shared quad EBO) */
        p_glGenVertexArrays(1, &s_vao_l3d[i]);
        p_glBindVertexArray(s_vao_l3d[i]);
        p_glGenBuffers(1, &s_vbo_l3d[i]);
        p_glBindBuffer(GL_ARRAY_BUFFER, s_vbo_l3d[i]);
        p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s_ebo_quad);
        s_cap_l3d[i] = 2048u;
        p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(s_cap_l3d[i] * sizeof(Gpu3DLineVert)), NULL, GL_STREAM_DRAW);
        setup_line3d_vao_attribs();

        /* 3D Plasma Points (indexed via shared quad EBO) */
        p_glGenVertexArrays(1, &s_vao_p3d[i]);
        p_glBindVertexArray(s_vao_p3d[i]);
        p_glGenBuffers(1, &s_vbo_p3d[i]);
        p_glBindBuffer(GL_ARRAY_BUFFER, s_vbo_p3d[i]);
        p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s_ebo_quad);
        s_cap_p3d[i] = 1024u;
        p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(s_cap_p3d[i] * sizeof(Gpu3DPointVert)), NULL, GL_STREAM_DRAW);
        p_glEnableVertexAttribArray(0);
        p_glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Gpu3DPointVert), (void *)offsetof(Gpu3DPointVert, px));
        p_glEnableVertexAttribArray(1);
        p_glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(Gpu3DPointVert), (void *)offsetof(Gpu3DPointVert, r));
        p_glEnableVertexAttribArray(2);
        p_glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(Gpu3DPointVert), (void *)offsetof(Gpu3DPointVert, u));

        /* 2D Colored UI / HUD */
        p_glGenVertexArrays(1, &s_vao_u2d[i]);
        p_glBindVertexArray(s_vao_u2d[i]);
        p_glGenBuffers(1, &s_vbo_u2d[i]);
        p_glBindBuffer(GL_ARRAY_BUFFER, s_vbo_u2d[i]);
        s_cap_u2d[i]  = 8192u;
        s_used_u2d[i] = 0u;
        p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(s_cap_u2d[i] * sizeof(Gpu2DVert)), NULL, GL_STREAM_DRAW);
        p_glEnableVertexAttribArray(0);
        p_glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Gpu2DVert), (void *)offsetof(Gpu2DVert, x));
        p_glEnableVertexAttribArray(1);
        p_glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(Gpu2DVert), (void *)offsetof(Gpu2DVert, r));
        p_glEnableVertexAttribArray(2);
        p_glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(Gpu2DVert), (void *)offsetof(Gpu2DVert, fx_u));

        /* 2D Batched Textured Quads (indexed via shared quad EBO) */
        p_glGenVertexArrays(1, &s_vao_t2d[i]);
        p_glBindVertexArray(s_vao_t2d[i]);
        p_glGenBuffers(1, &s_vbo_t2d[i]);
        p_glBindBuffer(GL_ARRAY_BUFFER, s_vbo_t2d[i]);
        p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s_ebo_quad);
        s_cap_t2d[i]        = 2048u;
        s_used_t2d_quads[i] = 0u;
        p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(s_cap_t2d[i] * 4u * sizeof(Tex2DVert)), NULL, GL_STREAM_DRAW);
        p_glEnableVertexAttribArray(0);
        p_glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Tex2DVert), (void *)offsetof(Tex2DVert, x));
        p_glEnableVertexAttribArray(1);
        p_glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Tex2DVert), (void *)offsetof(Tex2DVert, u));
        p_glEnableVertexAttribArray(2);
        p_glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(Tex2DVert), (void *)offsetof(Tex2DVert, r));
    }

    p_glBindVertexArray(0);
    return true;
}

/* ================= Public Lifecycle ================= */

static void gl_renderer_cleanup_internal(bool delete_gl_objects, bool reset_present_rect) {
    gl_sprites_shutdown(delete_gl_objects);
    gl_text_shutdown(delete_gl_objects);
    gl_shaders_destroy(&s_sh, delete_gl_objects);

    if (delete_gl_objects) {
        destroy_bloom_fbos();
        destroy_dump_fbo();
        if (s_rbo_retro_depth) p_glDeleteRenderbuffers(1, &s_rbo_retro_depth);
        if (s_tex_retro)       glDeleteTextures(1, &s_tex_retro);
        if (s_fbo_retro)       p_glDeleteFramebuffers(1, &s_fbo_retro);
        if (s_tex_resolve)     glDeleteTextures(1, &s_tex_resolve);
        if (s_rbo_color)       p_glDeleteRenderbuffers(1, &s_rbo_color);
        if (s_rbo_depth)       p_glDeleteRenderbuffers(1, &s_rbo_depth);
        if (s_fbo_resolve && s_fbo_resolve != s_fbo_msaa) p_glDeleteFramebuffers(1, &s_fbo_resolve);
        if (s_fbo_msaa)        p_glDeleteFramebuffers(1, &s_fbo_msaa);
        if (s_ebo_quad)        p_glDeleteBuffers(1, &s_ebo_quad);
        if (s_vbo_fs)          p_glDeleteBuffers(1, &s_vbo_fs);
        if (s_vao_fs)          p_glDeleteVertexArrays(1, &s_vao_fs);
        if (s_vbo_arena_m)     p_glDeleteBuffers(1, &s_vbo_arena_m);
        if (s_vao_arena_m)     p_glDeleteVertexArrays(1, &s_vao_arena_m);
        if (s_vbo_arena_l)     p_glDeleteBuffers(1, &s_vbo_arena_l);
        if (s_vao_arena_l)     p_glDeleteVertexArrays(1, &s_vao_arena_l);
        for (int i = 0; i < RING_SLOTS; i++) {
            if (s_vbo_m3d[i]) p_glDeleteBuffers(1, &s_vbo_m3d[i]);
            if (s_vao_m3d[i]) p_glDeleteVertexArrays(1, &s_vao_m3d[i]);
            if (s_vbo_l3d[i]) p_glDeleteBuffers(1, &s_vbo_l3d[i]);
            if (s_vao_l3d[i]) p_glDeleteVertexArrays(1, &s_vao_l3d[i]);
            if (s_vbo_p3d[i]) p_glDeleteBuffers(1, &s_vbo_p3d[i]);
            if (s_vao_p3d[i]) p_glDeleteVertexArrays(1, &s_vao_p3d[i]);
            if (s_vbo_u2d[i]) p_glDeleteBuffers(1, &s_vbo_u2d[i]);
            if (s_vao_u2d[i]) p_glDeleteVertexArrays(1, &s_vao_u2d[i]);
            if (s_vbo_t2d[i]) p_glDeleteBuffers(1, &s_vbo_t2d[i]);
            if (s_vao_t2d[i]) p_glDeleteVertexArrays(1, &s_vao_t2d[i]);
        }
    }

    s_bloom_fbo[0] = s_bloom_fbo[1] = 0; s_bloom_tex[0] = s_bloom_tex[1] = 0;
    s_bloom2_fbo[0] = s_bloom2_fbo[1] = 0; s_bloom2_tex[0] = s_bloom2_tex[1] = 0;
    s_bloom_w = s_bloom_h = s_bloom2_w = s_bloom2_h = 0;
    s_fbo_dump = 0; s_tex_dump = 0; s_dump_w = s_dump_h = 0;
    s_fbo_retro = 0; s_tex_retro = 0; s_rbo_retro_depth = 0;
    s_tex_resolve = 0; s_rbo_color = 0; s_rbo_depth = 0;
    s_fbo_resolve = 0; s_fbo_msaa = 0;
    s_ebo_quad = 0; s_vao_fs = 0; s_vbo_fs = 0;
    s_vao_arena_m = 0; s_vbo_arena_m = 0; s_cap_arena_m = 0;
    s_arena_base_m[0] = s_arena_base_m[1] = s_arena_base_m[2] = 0;
    s_vao_arena_l = 0; s_vbo_arena_l = 0; s_cap_arena_l = 0;
    s_uploaded_arena_ver = 0;
    memset(s_vao_m3d, 0, sizeof(s_vao_m3d)); memset(s_vbo_m3d, 0, sizeof(s_vbo_m3d)); memset(s_cap_m3d, 0, sizeof(s_cap_m3d));
    memset(s_vao_l3d, 0, sizeof(s_vao_l3d)); memset(s_vbo_l3d, 0, sizeof(s_vbo_l3d)); memset(s_cap_l3d, 0, sizeof(s_cap_l3d));
    memset(s_vao_p3d, 0, sizeof(s_vao_p3d)); memset(s_vbo_p3d, 0, sizeof(s_vbo_p3d)); memset(s_cap_p3d, 0, sizeof(s_cap_p3d));
    memset(s_vao_u2d, 0, sizeof(s_vao_u2d)); memset(s_vbo_u2d, 0, sizeof(s_vbo_u2d)); memset(s_cap_u2d, 0, sizeof(s_cap_u2d)); memset(s_used_u2d, 0, sizeof(s_used_u2d));
    memset(s_vao_t2d, 0, sizeof(s_vao_t2d)); memset(s_vbo_t2d, 0, sizeof(s_vbo_t2d)); memset(s_cap_t2d, 0, sizeof(s_cap_t2d)); memset(s_used_t2d_quads, 0, sizeof(s_used_t2d_quads));

    if (reset_present_rect) {
        s_present_x = s_present_y = s_present_w = s_present_h = 0;
        gpu3d_shutdown();
        free(s_dyn_m_stage);
        s_dyn_m_stage = NULL;
        s_dyn_m_stage_cap = 0;
    }
    s_u2d_cpu_cnt = 0;
    s_t2d_cpu_quads = 0;
    s_t2d_span_cnt = 0;
    s_last_gl_render_us = 0;
    s_trail_accum_ticks = 0.0f;
    s_fps_win_start_ns = 0;
    s_fps_win_frames = 0;
    s_fps_label[0] = '\0';
    s_clear_override = false;
    s_frame_is_retro = false;
    s_frame_uses_fbo = false;
    s_frame_bloom_w1 = s_frame_bloom_w2 = 0.0f;
    memset(&s_frame_fx, 0, sizeof(s_frame_fx));
    s_has_valid_gl_frame = false;
    s_checked_err = false;
    s_ready = false;
}

bool gl_renderer_init(int fb_w, int fb_h) {
    if (!gl_procs_load()) return false;

    const char *gl_rend = (const char *)glGetString(GL_RENDERER);
    const char *gl_ver  = (const char *)glGetString(GL_VERSION);
    GL_LOG("[GL] Renderer: %s | Version: %s\n",
           gl_rend ? gl_rend : "(null)",
           gl_ver  ? gl_ver  : "(null)");

    if (!gl_shaders_init(&s_sh)) {
        gl_renderer_cleanup_internal(true, false);
        return false;
    }
    if (!init_buffers() || !create_fbos(fb_w, fb_h) || !create_retro_fbo()) {
        gl_renderer_cleanup_internal(true, false);
        return false;
    }

    gl_sprites_init();
    gl_text_init();

    s_ring_3d = 0;
    s_ring_2d = 0;
    s_has_valid_gl_frame = false;
    s_checked_err = false;
    s_ready = true;

#ifdef SNAKES_GLES3
    const char *gl_api = "OpenGL ES 3.0";
#else
    const char *gl_api = "OpenGL 3.3";
#endif
    GL_LOG("[GL] Native GPU %s Renderer initialized (%dx%d, %dx MSAA, bloom=%s)\n",
           gl_api, s_fb_w, s_fb_h, s_msaa_samples,
           (s_sh.prog_bloom_extract && s_sh.prog_bloom_blur && s_bloom_fbo[0])
               ? (s_bloom2_fbo[0] ? "dual" : "single") : "off");
    return true;
}

void gl_renderer_resize(int fb_w, int fb_h) {
    if (!s_ready || fb_w <= 0 || fb_h <= 0) return;
    if (fb_w == s_fb_w && fb_h == s_fb_h &&
        sanitize_msaa_req(g_cfg.msaa_samples) == s_requested_msaa) return;
    create_fbos(fb_w, fb_h);
}

bool gl_renderer_is_ready(void) { return s_ready; }
bool gl_renderer_has_valid_frame(void) { return s_ready && s_has_valid_gl_frame; }

bool gl_renderer_verify_context(void) {
    if (!s_ready) return false;
    if (!gl_shaders_valid(&s_sh)) return false;
    if (!s_fbo_msaa    || !p_glIsFramebuffer(s_fbo_msaa))    return false;
    if (!s_fbo_resolve || !p_glIsFramebuffer(s_fbo_resolve)) return false;
    if (!s_tex_resolve || !glIsTexture(s_tex_resolve))       return false;
    if (!s_fbo_retro   || !p_glIsFramebuffer(s_fbo_retro))   return false;
    if (!s_tex_retro   || !glIsTexture(s_tex_retro))         return false;
    return true;
}

void gl_renderer_shutdown(void) {
    if (!s_ready && !gl_text_is_ft_ready()) return;
    gl_renderer_cleanup_internal(true, true);
}

void gl_renderer_on_context_lost(void) {
    gl_renderer_cleanup_internal(false, false);
}

/* ================= Batched 2D Text & Sprite Rendering ================= */

static void draw_text_batched(const uint16_t *chars, int len, int style, int align,
                              float box_x, float box_w, float box_y, float box_h, float scroll,
                              float cr, float cg, float cb, bool allow_widescreen_scissor) {
    if (len <= 0) return;

    bool use_hd_font = g_cfg.hd_renderer && g_cfg.hd_font && gl_text_is_ft_ready();
    if (use_hd_font) {
        float total_w = 0.0f;
        for (int i = 0; i < len; i++) {
            uint16_t ch = chars[i];
            if (ch == '\r' || ch == '\n' || ch == 0) continue;
            total_w += gl_text_get_glyph(style, ch)->adv;
        }
        float x = box_x;
        if (box_w > 0.0f) {
            if (align == 0)      x += (box_w - total_w) * 0.5f;
            else if (align == 2) x += (box_w - total_w);
        }
        float font_h = (style == 2) ? 16.0f : (style == 1 ? 10.5f : 10.0f);
        float cap_h  = (style == 2) ? 12.0f : (style == 1 ? 7.8f : 7.4f);
        float base_y = box_y + ((box_h > 0.0f) ? ((box_h + cap_h) * 0.5f) : font_h);

        bool overflow = (box_w > 0.0f && total_w > box_w);
        float scroll_off = 0.0f;
        float wrap_gap = (style == 2) ? 12.0f : 7.0f;
        if (overflow) {
            flush_all_2d();
            float period = total_w + wrap_gap;
            scroll_off = fmodf(scroll, period);
            if (scroll_off < 0.0f) scroll_off += period;
            x = box_x - scroll_off;
            apply_virt_scissor_cur(box_x, box_y - 2.0f,
                                   box_x + box_w, box_y + (box_h > 0.0f ? box_h : font_h + 4.0f));
        }

        GLuint atlas = gl_text_atlas_tex();
        bool draw_shadow = g_cfg.hd_shaders && (cr + cg + cb >= 0.30f);
        int passes = (overflow && scroll_off > 0.0f) ? 2 : 1;

        for (int pass = 0; pass < passes; pass++) {
            float start_x = (pass == 0) ? x : (x + total_w + wrap_gap);
            if (draw_shadow) {
                float sx = start_x;
                for (int i = 0; i < len; i++) {
                    uint16_t ch = chars[i];
                    if (ch == '\r' || ch == '\n' || ch == 0) continue;
                    const GlAtlasGlyph *ag = gl_text_get_glyph(style, ch);
                    if (ag->bw > 0.0f && ag->bh > 0.0f) {
                        float gx0 = sx + ag->bl + 0.55f;
                        float gy0 = base_y - ag->bt + 0.65f;
                        t2d_push_quad(atlas, 3, gx0, gy0, gx0 + ag->bw, gy0 + ag->bh,
                                      ag->u0, ag->v0, ag->u1, ag->v1,
                                      0.0f, 0.0f, 0.04f, 0.72f);
                    }
                    sx += ag->adv;
                }
            }
            float cx = start_x;
            for (int i = 0; i < len; i++) {
                uint16_t ch = chars[i];
                if (ch == '\r' || ch == '\n' || ch == 0) continue;
                const GlAtlasGlyph *ag = gl_text_get_glyph(style, ch);
                if (ag->bw > 0.0f && ag->bh > 0.0f) {
                    float gx0 = cx + ag->bl;
                    float gy0 = base_y - ag->bt;
                    t2d_push_quad(atlas, 3, gx0, gy0, gx0 + ag->bw, gy0 + ag->bh,
                                  ag->u0, ag->v0, ag->u1, ag->v1,
                                  cr, cg, cb, 1.0f);
                }
                cx += ag->adv;
            }
        }
        if (overflow) {
            flush_all_2d();
            apply_base_scissor_cur(allow_widescreen_scissor);
        }
        return;
    }

    /* Authentic Symbian bitmap pixel font (Vanilla / F8 off) */
    int total_w = 0;
    for (int i = 0; i < len; i++) total_w += font_char_advance(chars[i], style);
    int fh = (style == 2) ? 18 : (style == 1 ? 12 : 11);
    float x = box_x;
    if (box_w > 0.0f) {
        if (align == 0)      x += (box_w - (float)total_w) * 0.5f;
        else if (align == 2) x += (box_w - (float)total_w);
    }
    float y = box_y + ((box_h > 0.0f) ? ((box_h - (float)fh) * 0.5f) : 0.0f);
    float by = y + (float)fh;
    float top_y = (style == 2) ? (by - 16.0f) : (by - 9.0f);

    bool overflow = (box_w > 0.0f && (float)total_w > box_w);
    if (overflow) {
        flush_all_2d();
        float period = (float)total_w + ((style == 2) ? 12.0f : 7.0f);
        float so = fmodf(scroll, period);
        if (so < 0.0f) so += period;
        x = box_x - so;
        apply_virt_scissor_cur(box_x, box_y, box_x + box_w, box_y + (box_h > 0.0f ? box_h : (float)fh));
    }

    float cx = x;
    for (int i = 0; i < len; i++) {
        uint16_t ch = chars[i];
        if (ch == '\r' || ch == '\n' || ch == 0) continue;
        const BitmapGlyph *g = font_get_glyph(ch);
        const BitmapGlyph *bo = (style == 1) ? font_get_bold_override(ch) : NULL;
        float sc = (style == 2) ? 2.0f : 1.0f;
        for (int ry = 0; ry < 9; ry++) {
            uint8_t bits = bo ? bo->rows[ry] : g->rows[ry];
            if (!bits) continue;
            uint16_t row = (style == 1 && !bo) ? ((uint16_t)bits | ((uint16_t)bits >> 1)) : (uint16_t)bits;
            for (int rx = 0; rx < 8; rx++) {
                if (row & (0x80u >> rx)) {
                    float px0 = cx + (float)rx * sc, py0 = top_y + (float)ry * sc;
                    float px1 = px0 + sc, py1 = py0 + sc;
                    Gpu2DVert v0 = { px0, py0, cr, cg, cb, 1.0f, 0, 0, 0 };
                    Gpu2DVert v1 = { px1, py0, cr, cg, cb, 1.0f, 0, 0, 0 };
                    Gpu2DVert v2 = { px1, py1, cr, cg, cb, 1.0f, 0, 0, 0 };
                    Gpu2DVert v3 = { px0, py1, cr, cg, cb, 1.0f, 0, 0, 0 };
                    u2d_push_tri(v0, v1, v2);
                    u2d_push_tri(v0, v2, v3);
                }
            }
        }
        cx += (float)font_char_advance(ch, style);
    }
    if (overflow) {
        flush_all_2d();
        apply_base_scissor_cur(allow_widescreen_scissor);
    }
}

static void draw_2d_cmd_list(const Gpu2DCmd *cmds, uint32_t count,
                             uint32_t lut_black, bool allow_widescreen_scissor) {
    if (count == 0) return;

    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    for (uint32_t i = 0; i < count; i++) {
        const Gpu2DCmd *c = &cmds[i];
        switch (c->kind) {
            case GPU2D_TRIS:
                if (c->u.tris.num_verts > 0) {
                    u2d_push_verts(&g_gpu3d.verts2d[c->u.tris.first_vert], c->u.tris.num_verts);
                }
                break;

            case GPU2D_SPRITE: {
                uint32_t spr = c->u.sprite.spr_addr;
                if (!spr || mem_r8(spr + 0x2Cu) == 0) break;

                int32_t  hot_x    = (int32_t)mem_r32(spr + 0x04u);
                int32_t  hot_y    = (int32_t)mem_r32(spr + 0x08u);
                uint32_t frms_arr = mem_r32(spr + 0x0Cu);
                int32_t  num_frms = (int32_t)mem_r32(spr + 0x18u);
                int32_t  w        = (int32_t)mem_r32(spr + 0x1Cu);
                int32_t  h        = (int32_t)mem_r32(spr + 0x20u);
                uint8_t  has_mask = mem_r8(spr + 0x24u);
                int32_t  def_frm  = (int32_t)mem_r32(spr + 0x28u);
                int32_t  scale    = (int32_t)mem_r32(spr + 0x30u) + 1;
                if (!frms_arr || num_frms <= 0 || w <= 0 || h <= 0) break;

                int frame = (c->u.sprite.flags & 0x02u) ? c->u.sprite.req_frm : def_frm;
                while (frame < 0) frame += num_frms;
                while (frame >= num_frms) frame -= num_frms;

                uint32_t pix_addr = mem_r32(frms_arr + (uint32_t)frame * 4u);
                GLuint tex = gl_sprites_get_texture(pix_addr, w, h, has_mask);
                if (!tex) break;

                float u_max = 1.0f, draw_w = (float)w;
                if (c->u.sprite.flags & 0x20u) {
                    float frac = (float)c->u.sprite.crop_fp * (1.0f / 4096.0f);
                    if (frac < 0.0f) frac = 0.0f;
                    if (frac > 1.0f) frac = 1.0f;
                    draw_w = (float)w * frac;
                    u_max = frac;
                    if (draw_w <= 0.0f) break;
                }

                float dx0 = (float)(c->u.sprite.cmd_x - hot_x * scale) + c->u.sprite.subpx_x;
                float dy0 = (float)(c->u.sprite.cmd_y - hot_y * scale) + c->u.sprite.subpx_y;
                float dx1 = dx0 + draw_w * (float)scale;
                float dy1 = dy0 + (float)(h * scale);

                float tr = 1.0f, tg = 1.0f, tb = 1.0f, ta = 1.0f;
                int spr_mode = 0;
                if (c->u.sprite.flags & 0x01u) {
                    unpack_4k(c->u.sprite.tint_val, &tr, &tg, &tb);
                    spr_mode = has_mask ? 1 : 2;
                } else if (c->u.sprite.flags & 0x10u) {
                    if (lut_black) {
                        uint16_t mapped = mem_r16(lut_black + (((uint32_t)c->u.sprite.alpha_lv << 12) | 0x0FFFu) * 2u);
                        ta = (float)((mapped >> 8) & 0xFu) * (1.0f / 15.0f);
                    } else {
                        ta = (float)(15u - c->u.sprite.alpha_lv) * (1.0f / 15.0f);
                    }
                }
                t2d_push_quad(tex, spr_mode, dx0, dy0, dx1, dy1,
                              0.0f, 0.0f, u_max, 1.0f, tr, tg, tb, ta);
                break;
            }

            case GPU2D_TEXT: {
                float cr, cg, cb;
                unpack_4k(c->u.text.color4k, &cr, &cg, &cb);
                draw_text_batched(&g_gpu3d.text_pool[c->u.text.char_off],
                                  (int)c->u.text.len, (int)c->u.text.style, (int)c->u.text.align,
                                  (float)c->u.text.box_x, (float)c->u.text.box_w,
                                  (float)c->u.text.box_y, (float)c->u.text.box_h,
                                  (float)c->u.text.scroll, cr, cg, cb, allow_widescreen_scissor);
                break;
            }

            default:
                break;
        }
    }
    flush_all_2d();
}

static void draw_fade_quad(const InterpRenderFx *fx) {
    if (!fx->fade_active || fx->fade_alpha <= 0.001f) return;
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    float c = fx->fade_white ? 1.0f : 0.0f;
    Gpu2DVert q[4] = {
        { s_proj_l, s_proj_t, c, c, c, fx->fade_alpha, 0, 0, 0 },
        { s_proj_r, s_proj_t, c, c, c, fx->fade_alpha, 0, 0, 0 },
        { s_proj_r, s_proj_b, c, c, c, fx->fade_alpha, 0, 0, 0 },
        { s_proj_l, s_proj_b, c, c, c, fx->fade_alpha, 0, 0, 0 }
    };
    u2d_push_tri(q[0], q[1], q[2]);
    u2d_push_tri(q[0], q[2], q[3]);
    u2d_flush();
}

/* ================= Native Float32 GPU 3D Scene Pass ================= */

static void build_gpu_view_proj(float col_major[16], float vp_rows[4][4]) {
    float ox = 2.0f / (s_proj_r - s_proj_l);
    float bx = -1.0f - ox * s_proj_l;
    float oy = -2.0f / (s_proj_b - s_proj_t);
    float by = 1.0f - oy * s_proj_t;

    float sx = ox * g_gpu3d.vp_sx;
    float tx = ox * g_gpu3d.vp_tx + bx;
    float sy = oy * g_gpu3d.vp_sy;
    float ty = oy * g_gpu3d.vp_ty + by;

    for (int c = 0; c < 4; c++) {
        float r0 = sx * g_gpu3d.view_proj_row[0][c] + tx * g_gpu3d.view_proj_row[3][c];
        float r1 = sy * g_gpu3d.view_proj_row[1][c] + ty * g_gpu3d.view_proj_row[3][c];
        float r3 = g_gpu3d.view_proj_row[3][c];
        vp_rows[0][c] = r0;
        vp_rows[1][c] = r1;
        vp_rows[2][c] = 0.0f;
        vp_rows[3][c] = r3;
        col_major[c * 4 + 0] = r0;
        col_major[c * 4 + 1] = r1;
        col_major[c * 4 + 2] = 0.0f;
        col_major[c * 4 + 3] = r3;
    }
}

static bool torus_copy_visible(const float vp_rows[4][4], float off_x, float off_z,
                               float half_x, float half_z, float z_near, float z_far) {
    float xs[2] = { off_x - half_x, off_x + half_x };
    float ys[2] = { -2.5f, 2.5f };
    float zs[2] = { off_z - half_z, off_z + half_z };
    uint32_t all_out = 0x3Fu;
    for (int iz = 0; iz < 2; iz++) {
        for (int iy = 0; iy < 2; iy++) {
            for (int ix = 0; ix < 2; ix++) {
                float x = xs[ix], y = ys[iy], z = zs[iz];
                float cw = vp_rows[3][0] * x + vp_rows[3][1] * y + vp_rows[3][2] * z + vp_rows[3][3];
                uint32_t code = 0;
                if (cw < z_near) code |= 1u;
                if (cw > z_far)  code |= 2u;
                if (cw > 0.01f) {
                    float cx = vp_rows[0][0] * x + vp_rows[0][1] * y + vp_rows[0][2] * z + vp_rows[0][3];
                    float cy = vp_rows[1][0] * x + vp_rows[1][1] * y + vp_rows[1][2] * z + vp_rows[1][3];
                    if (cx < -cw * 1.15f) code |= 4u;
                    if (cx >  cw * 1.15f) code |= 8u;
                    if (cy < -cw * 1.15f) code |= 16u;
                    if (cy >  cw * 1.15f) code |= 32u;
                }
                all_out &= code;
            }
        }
    }
    return all_out == 0;
}

static void render_3d_scene_gpu(float fog_r, float fog_g, float fog_b, bool retro_mode) {
    if (!g_gpu3d.has_3d) return;

    s_ring_3d = (s_ring_3d + 1) & (RING_SLOTS - 1);
    int slot = s_ring_3d;

    float vp_col[16], vp_rows[4][4];
    build_gpu_view_proj(vp_col, vp_rows);

    bool use_hd_sh  = !retro_mode && g_cfg.hd_shaders;
    bool use_hd_fog = !retro_mode && g_cfg.hd_fog;
    float fog_mode  = use_hd_fog ? 1.0f : 2.0f; /* 1=HD smooth fog, 2=retro 16-step fog */

    float fog_scale = use_hd_fog ? gl_portrait_fog_scale() : 1.0f;
    float z_near = g_gpu3d.near_z;
    float base_far = g_gpu3d.far_z;
    float eff_far = base_far * fog_scale;
    float z_far = use_hd_fog ? (eff_far * 1.375f) : base_far;
    if (z_far <= z_near + 0.5f) z_far = z_near + 8.0f;

    float depth_A = (z_far + z_near) / (z_far - z_near);
    float depth_B = (-2.0f * z_near * z_far) / (z_far - z_near);

    float fog_std_s = eff_far * 0.34f;
    float fog_std_e = eff_far * 0.90f;
    float fog_em_s  = eff_far * 0.52f;
    float fog_em_e  = eff_far * 0.94f;

    /* Precompute visible toroidal wrap offsets (if active) */
    float torus_off[48][2];
    int   torus_cnt = 0;
    if (!retro_mode && g_gpu3d.has_torus_wrap && use_hd_fog &&
        g_gpu3d.torus_span_x > 0.1f && g_gpu3d.torus_span_z > 0.1f) {
        float sx = g_gpu3d.torus_span_x;
        float sz = g_gpu3d.torus_span_z;
        float hx = sx * 0.55f + (g_gpu3d.arena_active ? fabsf(g_gpu3d.arena_shift_x) : 0.0f);
        float hz = sz * 0.55f + (g_gpu3d.arena_active ? fabsf(g_gpu3d.arena_shift_z) : 0.0f);
        int ring_x = (fog_scale > 1.01f) ? ((sx < 30.0f) ? 3 : 2) : 1;
        int ring_z = (fog_scale > 1.01f) ? ((sz < 30.0f) ? 3 : 2) : 1;
        for (int oz = -ring_z; oz <= ring_z; oz++) {
            for (int ox = -ring_x; ox <= ring_x; ox++) {
                if (ox == 0 && oz == 0) continue;
                float fx = (float)ox * sx;
                float fz = (float)oz * sz;
                if (torus_cnt < 48 && torus_copy_visible(vp_rows, fx, fz, hx, hz, z_near, z_far)) {
                    torus_off[torus_cnt][0] = fx;
                    torus_off[torus_cnt][1] = fz;
                    torus_cnt++;
                }
            }
        }
    }

    /* Upload persistent VRAM arena VBOs ONLY when arena geometry actually changed (21.3 Hz!) */
    uint32_t arena_m = g_gpu3d.arena_active
        ? (g_gpu3d.arena_mesh_cnt[0] + g_gpu3d.arena_mesh_cnt[1] + g_gpu3d.arena_mesh_cnt[2]) : 0u;
    uint32_t arena_l = g_gpu3d.arena_active ? (g_gpu3d.arena_lines_cnt >> 2) : 0u;
    if (arena_l > MAX_QUAD_EBO) arena_l = MAX_QUAD_EBO;

    if (g_gpu3d.arena_active && s_uploaded_arena_ver != g_gpu3d.arena_version) {
        if (arena_m > 0) {
            p_glBindVertexArray(s_vao_arena_m);
            p_glBindBuffer(GL_ARRAY_BUFFER, s_vbo_arena_m);
            if (arena_m > s_cap_arena_m) {
                uint32_t ncap = s_cap_arena_m ? s_cap_arena_m : 4096u;
                while (ncap < arena_m) ncap *= 2u;
                s_cap_arena_m = ncap;
            }
            /* Orphan buffer before upload so driver never stalls on an in-flight draw */
            p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(s_cap_arena_m * sizeof(Gpu3DVert)),
                           NULL, GL_DYNAMIC_DRAW);
            uint32_t cur = 0;
            for (int b = 0; b < 3; b++) {
                s_arena_base_m[b] = cur;
                uint32_t cnt = g_gpu3d.arena_mesh_cnt[b];
                if (cnt > 0) {
                    p_glBufferSubData(GL_ARRAY_BUFFER,
                                      (GLintptr)(cur * sizeof(Gpu3DVert)),
                                      (GLsizeiptr)(cnt * sizeof(Gpu3DVert)),
                                      g_gpu3d.arena_mesh[b]);
                    cur += cnt;
                }
            }
        }
        if (arena_l > 0) {
            p_glBindVertexArray(s_vao_arena_l);
            p_glBindBuffer(GL_ARRAY_BUFFER, s_vbo_arena_l);
            if (arena_l * 4u > s_cap_arena_l) {
                uint32_t ncap = s_cap_arena_l ? s_cap_arena_l : 2048u;
                while (ncap < arena_l * 4u) ncap *= 2u;
                s_cap_arena_l = ncap;
            }
            p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(s_cap_arena_l * sizeof(Gpu3DLineVert)),
                           NULL, GL_DYNAMIC_DRAW);
            p_glBufferSubData(GL_ARRAY_BUFFER, 0,
                              (GLsizeiptr)(arena_l * 4u * sizeof(Gpu3DLineVert)),
                              g_gpu3d.arena_lines);
        }
        s_uploaded_arena_ver = g_gpu3d.arena_version;
    }

    /* Pre-pack hardware instancing offset tables (primary + up to 48 toroidal wrap copies) */
    float arena_inst_off[49 * 3];
    float torus_inst_off[48 * 3];
    int   arena_inst_cnt = 1 + torus_cnt;
    {
        float sx = g_gpu3d.arena_shift_x;
        float sz = g_gpu3d.arena_shift_z;
        arena_inst_off[0] = sx;
        arena_inst_off[1] = 0.0f;
        arena_inst_off[2] = sz;
        for (int tc = 0; tc < torus_cnt; tc++) {
            float tx = torus_off[tc][0];
            float tz = torus_off[tc][1];
            arena_inst_off[(tc + 1) * 3 + 0] = sx + tx;
            arena_inst_off[(tc + 1) * 3 + 1] = 0.0f;
            arena_inst_off[(tc + 1) * 3 + 2] = sz + tz;
            torus_inst_off[tc * 3 + 0] = tx;
            torus_inst_off[tc * 3 + 1] = 0.0f;
            torus_inst_off[tc * 3 + 2] = tz;
        }
    }
    static const float kZeroOff[3] = { 0.0f, 0.0f, 0.0f };

    /* 1. Opaque 3D Meshes (persistent VRAM arena + small dynamic per-frame objects) */
    uint32_t dyn_m = g_gpu3d.mesh3d_cnt[0] + g_gpu3d.mesh3d_cnt[1] + g_gpu3d.mesh3d_cnt[2];
    if (arena_m > 0 || dyn_m > 0) {
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glDepthFunc(GL_LEQUAL);
        glDisable(GL_BLEND);

        p_glUseProgram(s_sh.prog_mesh3d);
        p_glUniformMatrix4fv(s_sh.m3d_view_proj, 1, GL_FALSE, vp_col);
        p_glUniform4f(s_sh.m3d_light_dir, g_gpu3d.light_x, g_gpu3d.light_y,
                      g_gpu3d.light_z, g_gpu3d.light_intensity);
        p_glUniform4f(s_sh.m3d_fog_color, fog_r, fog_g, fog_b, fog_mode);
        p_glUniform4f(s_sh.m3d_fog_params, fog_std_s, fog_std_e, fog_em_s, fog_em_e);
        p_glUniform4f(s_sh.m3d_retro_fog, z_near, g_gpu3d.fog_range, g_gpu3d.fog_scale, 0.0f);
        p_glUniform1f(s_sh.m3d_hd_shaders, use_hd_sh ? 1.0f : 0.0f);

        int cur_cull = -1;

        /* 1a. Cached VRAM arena (single hardware-instanced draw per culling bucket!) */
        if (arena_m > 0) {
            p_glBindVertexArray(s_vao_arena_m);
            p_glUniform3fv(s_sh.m3d_world_offsets, (GLsizei)arena_inst_cnt, arena_inst_off);
            p_glUniform4f(s_sh.m3d_depth_params, depth_A, depth_B, z_near, 1.0f);
            for (int b = 0; b < 3; b++) {
                uint32_t cnt = g_gpu3d.arena_mesh_cnt[b];
                if (cnt == 0) continue;
                if (cur_cull != b) {
                    if (b == 0) {
                        glDisable(GL_CULL_FACE);
                    } else {
                        glEnable(GL_CULL_FACE);
                        glFrontFace(b == 1 ? GL_CCW : GL_CW);
                        glCullFace(GL_BACK);
                    }
                    cur_cull = b;
                }
                if (arena_inst_cnt > 1) {
                    p_glDrawArraysInstanced(GL_TRIANGLES, (GLint)s_arena_base_m[b], (GLsizei)cnt,
                                            (GLsizei)arena_inst_cnt);
                } else {
                    glDrawArrays(GL_TRIANGLES, (GLint)s_arena_base_m[b], (GLsizei)cnt);
                }
            }
        }

        /* 1b. Dynamic 3D meshes (snake, pickups, BIX, explosions) — coalesced single upload */
        if (dyn_m > 0) {
            p_glBindVertexArray(s_vao_m3d[slot]);
            p_glBindBuffer(GL_ARRAY_BUFFER, s_vbo_m3d[slot]);
            if (dyn_m > s_cap_m3d[slot]) {
                uint32_t ncap = s_cap_m3d[slot] ? s_cap_m3d[slot] : 4096u;
                while (ncap < dyn_m) ncap *= 2u;
                p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(ncap * sizeof(Gpu3DVert)), NULL, GL_STREAM_DRAW);
                s_cap_m3d[slot] = ncap;
            }
            uint32_t base_m[3] = { 0, 0, 0 };
            int non_empty_buckets = 0;
            int single_bucket = -1;
            uint32_t cur = 0;
            for (int b = 0; b < 3; b++) {
                base_m[b] = cur;
                uint32_t cnt = g_gpu3d.mesh3d_cnt[b];
                if (cnt > 0) {
                    non_empty_buckets++;
                    single_bucket = b;
                    cur += cnt;
                }
            }
            if (non_empty_buckets == 1) {
                p_glBufferSubData(GL_ARRAY_BUFFER, 0,
                                  (GLsizeiptr)(dyn_m * sizeof(Gpu3DVert)),
                                  g_gpu3d.mesh3d[single_bucket]);
            } else {
                if (dyn_m > s_dyn_m_stage_cap) {
                    uint32_t ncap = s_dyn_m_stage_cap ? s_dyn_m_stage_cap : 4096u;
                    while (ncap < dyn_m) ncap *= 2u;
                    Gpu3DVert *nb = (Gpu3DVert *)realloc(s_dyn_m_stage, (size_t)ncap * sizeof(Gpu3DVert));
                    if (nb) {
                        s_dyn_m_stage = nb;
                        s_dyn_m_stage_cap = ncap;
                    }
                }
                if (s_dyn_m_stage && dyn_m <= s_dyn_m_stage_cap) {
                    for (int b = 0; b < 3; b++) {
                        uint32_t cnt = g_gpu3d.mesh3d_cnt[b];
                        if (cnt > 0) {
                            memcpy(&s_dyn_m_stage[base_m[b]], g_gpu3d.mesh3d[b],
                                   (size_t)cnt * sizeof(Gpu3DVert));
                        }
                    }
                    p_glBufferSubData(GL_ARRAY_BUFFER, 0,
                                      (GLsizeiptr)(dyn_m * sizeof(Gpu3DVert)),
                                      s_dyn_m_stage);
                } else {
                    for (int b = 0; b < 3; b++) {
                        uint32_t cnt = g_gpu3d.mesh3d_cnt[b];
                        if (cnt > 0) {
                            p_glBufferSubData(GL_ARRAY_BUFFER,
                                              (GLintptr)(base_m[b] * sizeof(Gpu3DVert)),
                                              (GLsizeiptr)(cnt * sizeof(Gpu3DVert)),
                                              g_gpu3d.mesh3d[b]);
                        }
                    }
                }
            }

            /* Primary dynamic meshes */
            p_glUniform3fv(s_sh.m3d_world_offsets, 1, kZeroOff);
            p_glUniform4f(s_sh.m3d_depth_params, depth_A, depth_B, z_near, 1.0f);
            bool any_dyn_torus = false;
            for (int b = 0; b < 3; b++) {
                uint32_t cnt = g_gpu3d.mesh3d_cnt[b];
                if (cnt == 0) continue;
                if (cur_cull != b) {
                    if (b == 0) {
                        glDisable(GL_CULL_FACE);
                    } else {
                        glEnable(GL_CULL_FACE);
                        glFrontFace(b == 1 ? GL_CCW : GL_CW);
                        glCullFace(GL_BACK);
                    }
                    cur_cull = b;
                }
                glDrawArrays(GL_TRIANGLES, (GLint)base_m[b], (GLsizei)cnt);
                if (torus_cnt > 0 && g_gpu3d.torus_mesh_end[b] > g_gpu3d.torus_mesh_start[b]) {
                    any_dyn_torus = true;
                }
            }

            /* Hardware-instanced toroidal wrap copies (uncollected pickups) */
            if (any_dyn_torus) {
                p_glUniform3fv(s_sh.m3d_world_offsets, (GLsizei)torus_cnt, torus_inst_off);
                p_glUniform4f(s_sh.m3d_depth_params, depth_A, depth_B, z_near, 0.0f);
                for (int b = 0; b < 3; b++) {
                    if (g_gpu3d.torus_mesh_end[b] <= g_gpu3d.torus_mesh_start[b]) continue;
                    if (cur_cull != b) {
                        if (b == 0) {
                            glDisable(GL_CULL_FACE);
                        } else {
                            glEnable(GL_CULL_FACE);
                            glFrontFace(b == 1 ? GL_CCW : GL_CW);
                            glCullFace(GL_BACK);
                        }
                        cur_cull = b;
                    }
                    uint32_t t_first = base_m[b] + g_gpu3d.torus_mesh_start[b];
                    uint32_t t_cnt   = g_gpu3d.torus_mesh_end[b] - g_gpu3d.torus_mesh_start[b];
                    p_glDrawArraysInstanced(GL_TRIANGLES, (GLint)t_first, (GLsizei)t_cnt,
                                            (GLsizei)torus_cnt);
                }
            }
        }
    }

    /* 2. 3D Screen-Expanded AA Neon Lines (cached arena wireframe + dynamic neon ribs) */
    uint32_t dyn_l = g_gpu3d.lines3d_cnt >> 2;
    if (dyn_l > MAX_QUAD_EBO) dyn_l = MAX_QUAD_EBO;
    if (arena_l > 0 || dyn_l > 0) {
        glDisable(GL_CULL_FACE);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glDepthFunc(GL_LEQUAL);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        p_glUseProgram(s_sh.prog_line3d);
        p_glUniformMatrix4fv(s_sh.l3d_view_proj, 1, GL_FALSE, vp_col);
        p_glUniform4f(s_sh.l3d_depth_params, depth_A, depth_B, z_near, 0.0f);
        p_glUniform4f(s_sh.l3d_viewport, (float)s_cur_vp_w, (float)s_cur_vp_h,
                      s_proj_r - s_proj_l, s_proj_b - s_proj_t);
        p_glUniform4f(s_sh.l3d_fog_color, fog_r, fog_g, fog_b, fog_mode);
        p_glUniform4f(s_sh.l3d_fog_params, fog_std_s, fog_std_e, fog_em_s, fog_em_e);
        p_glUniform4f(s_sh.l3d_retro_fog, z_near, g_gpu3d.fog_range, g_gpu3d.fog_scale, 0.0f);
        p_glUniform1f(s_sh.l3d_hd_shaders, use_hd_sh ? 1.0f : 0.0f);

        if (arena_l > 0) {
            p_glBindVertexArray(s_vao_arena_l);
            p_glUniform3fv(s_sh.l3d_world_offsets, (GLsizei)arena_inst_cnt, arena_inst_off);
            if (arena_inst_cnt > 1) {
                p_glDrawElementsInstanced(GL_TRIANGLES, (GLsizei)(arena_l * 6u), GL_UNSIGNED_INT,
                                          (void *)0, (GLsizei)arena_inst_cnt);
            } else {
                glDrawElements(GL_TRIANGLES, (GLsizei)(arena_l * 6u), GL_UNSIGNED_INT, (void *)0);
            }
        }

        if (dyn_l > 0) {
            p_glBindVertexArray(s_vao_l3d[slot]);
            p_glBindBuffer(GL_ARRAY_BUFFER, s_vbo_l3d[slot]);
            if (dyn_l * 4u > s_cap_l3d[slot]) {
                uint32_t ncap = s_cap_l3d[slot] ? s_cap_l3d[slot] : 2048u;
                while (ncap < dyn_l * 4u) ncap *= 2u;
                p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(ncap * sizeof(Gpu3DLineVert)), NULL, GL_STREAM_DRAW);
                s_cap_l3d[slot] = ncap;
            }
            p_glBufferSubData(GL_ARRAY_BUFFER, 0,
                              (GLsizeiptr)(dyn_l * 4u * sizeof(Gpu3DLineVert)),
                              g_gpu3d.lines3d);

            p_glUniform3fv(s_sh.l3d_world_offsets, 1, kZeroOff);
            glDrawElements(GL_TRIANGLES, (GLsizei)(dyn_l * 6u), GL_UNSIGNED_INT, (void *)0);

            if (torus_cnt > 0 && g_gpu3d.torus_line_end > g_gpu3d.torus_line_start) {
                uint32_t tl_first = g_gpu3d.torus_line_start >> 2;
                uint32_t tl_cnt   = (g_gpu3d.torus_line_end - g_gpu3d.torus_line_start) >> 2;
                if (tl_first + tl_cnt > MAX_QUAD_EBO) tl_cnt = (tl_first < MAX_QUAD_EBO) ? (MAX_QUAD_EBO - tl_first) : 0u;
                if (tl_cnt > 0) {
                    p_glUniform3fv(s_sh.l3d_world_offsets, (GLsizei)torus_cnt, torus_inst_off);
                    p_glDrawElementsInstanced(GL_TRIANGLES, (GLsizei)(tl_cnt * 6u), GL_UNSIGNED_INT,
                                              (void *)(uintptr_t)(tl_first * 6u * sizeof(uint32_t)),
                                              (GLsizei)torus_cnt);
                }
            }
        }
    }

    /* 3. 3D Glowing Plasma Orb Points */
    uint32_t n_pverts = g_gpu3d.points3d_cnt;
    if (n_pverts >= 4u) {
        uint32_t n_pts = n_pverts >> 2;
        if (n_pts > MAX_QUAD_EBO) n_pts = MAX_QUAD_EBO;

        glDisable(GL_CULL_FACE);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glDepthFunc(GL_LEQUAL);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        p_glBindVertexArray(s_vao_p3d[slot]);
        p_glBindBuffer(GL_ARRAY_BUFFER, s_vbo_p3d[slot]);
        if (n_pts * 4u > s_cap_p3d[slot]) {
            uint32_t ncap = s_cap_p3d[slot] ? s_cap_p3d[slot] : 1024u;
            while (ncap < n_pts * 4u) ncap *= 2u;
            p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(ncap * sizeof(Gpu3DPointVert)), NULL, GL_STREAM_DRAW);
            s_cap_p3d[slot] = ncap;
        }
        p_glBufferSubData(GL_ARRAY_BUFFER, 0,
                          (GLsizeiptr)(n_pts * 4u * sizeof(Gpu3DPointVert)),
                          g_gpu3d.points3d);

        p_glUseProgram(s_sh.prog_point3d);
        p_glUniformMatrix4fv(s_sh.p3d_view_proj, 1, GL_FALSE, vp_col);
        p_glUniform3f(s_sh.p3d_world_offset, 0.0f, 0.0f, 0.0f);
        p_glUniform4f(s_sh.p3d_depth_params, depth_A, depth_B, z_near, 0.0f);
        p_glUniform2f(s_sh.p3d_virt_size, s_proj_r - s_proj_l, s_proj_b - s_proj_t);
        p_glUniform4f(s_sh.p3d_fog_color, fog_r, fog_g, fog_b, fog_mode);
        p_glUniform4f(s_sh.p3d_fog_params, fog_std_s, fog_std_e, fog_em_s, fog_em_e);
        p_glUniform4f(s_sh.p3d_retro_fog, z_near, g_gpu3d.fog_range, g_gpu3d.fog_scale, 0.0f);
        p_glUniform1f(s_sh.p3d_hd_shaders, use_hd_sh ? 1.0f : 0.0f);

        glDrawElements(GL_TRIANGLES, (GLsizei)(n_pts * 6u), GL_UNSIGNED_INT, (void *)0);
    }

    glDisable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
}

/* ================= Dual-Scale Bloom Pipeline (from Resolved 3D Scene) ================= */

static void run_bloom_passes(void) {
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_BLEND);

    p_glBindVertexArray(s_vao_fs);
    p_glActiveTexture(GL_TEXTURE0);

    /* Bright-pass extract -> bloom tier 1 (1/4 res) */
    p_glBindFramebuffer(GL_FRAMEBUFFER, s_bloom_fbo[0]);
    glViewport(0, 0, s_bloom_w, s_bloom_h);
    p_glUseProgram(s_sh.prog_bloom_extract);
    glBindTexture(GL_TEXTURE_2D, s_tex_resolve);
    glDrawArrays(GL_TRIANGLES, 0, 6);

    /* Tier 1 separable Gaussian blur (tight neon core) */
    p_glUseProgram(s_sh.prog_bloom_blur);

    p_glBindFramebuffer(GL_FRAMEBUFFER, s_bloom_fbo[1]);
    p_glUniform2f(s_sh.bblur_step, 1.15f / (float)s_bloom_w, 0.0f);
    glBindTexture(GL_TEXTURE_2D, s_bloom_tex[0]);
    glDrawArrays(GL_TRIANGLES, 0, 6);

    p_glBindFramebuffer(GL_FRAMEBUFFER, s_bloom_fbo[0]);
    p_glUniform2f(s_sh.bblur_step, 0.0f, 1.15f / (float)s_bloom_h);
    glBindTexture(GL_TEXTURE_2D, s_bloom_tex[1]);
    glDrawArrays(GL_TRIANGLES, 0, 6);

    /* Tier 2 separable Gaussian blur at 1/8 res (wide atmospheric neon halo) */
    if (s_bloom2_fbo[0] && s_bloom2_fbo[1] && s_bloom2_w > 0 && s_bloom2_h > 0) {
        glViewport(0, 0, s_bloom2_w, s_bloom2_h);

        p_glBindFramebuffer(GL_FRAMEBUFFER, s_bloom2_fbo[1]);
        p_glUniform2f(s_sh.bblur_step, 1.25f / (float)s_bloom2_w, 0.0f);
        glBindTexture(GL_TEXTURE_2D, s_bloom_tex[0]);
        glDrawArrays(GL_TRIANGLES, 0, 6);

        p_glBindFramebuffer(GL_FRAMEBUFFER, s_bloom2_fbo[0]);
        p_glUniform2f(s_sh.bblur_step, 0.0f, 1.25f / (float)s_bloom2_h);
        glBindTexture(GL_TEXTURE_2D, s_bloom2_tex[1]);
        glDrawArrays(GL_TRIANGLES, 0, 6);

        p_glBindFramebuffer(GL_FRAMEBUFFER, s_bloom2_fbo[1]);
        p_glUniform2f(s_sh.bblur_step, 2.05f / (float)s_bloom2_w, 0.0f);
        glBindTexture(GL_TEXTURE_2D, s_bloom2_tex[0]);
        glDrawArrays(GL_TRIANGLES, 0, 6);

        p_glBindFramebuffer(GL_FRAMEBUFFER, s_bloom2_fbo[0]);
        p_glUniform2f(s_sh.bblur_step, 0.0f, 2.05f / (float)s_bloom2_h);
        glBindTexture(GL_TEXTURE_2D, s_bloom2_tex[1]);
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }
}

/* ================= Clear / Motion-Trail Helper ================= */

static void apply_clear_or_trail(uint32_t rend, uint32_t cm, bool clear_white,
                                 const InterpRenderFx *fx, float dt_ticks,
                                 float *out_cr, float *out_cg, float *out_cb) {
    float cr = 0.0f, cg = 0.0f, cb = 0.0f;
    if (s_clear_override && cm == 1u && !clear_white) {
        cr = s_clear_ovr_r; cg = s_clear_ovr_g; cb = s_clear_ovr_b;
        glClearColor(cr, cg, cb, 1.0f);
        glDepthMask(GL_TRUE);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    } else if (cm == 1u) {
        if (clear_white) { cr = cg = cb = 1.0f; }
        glClearColor(cr, cg, cb, 1.0f);
        glDepthMask(GL_TRUE);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    } else if (cm == 2u || cm == 3u) {
        glDepthMask(GL_TRUE);
        glClear(GL_DEPTH_BUFFER_BIT);
        cr = cg = cb = (cm == 3u) ? 1.0f : 0.0f;

        /* Accumulate sub-tick elapsed time before blending onto an 8-bit RGBA8 FBO:
         * avoids both high-FPS floor speed-up and 8-bit rounding stall at 1k-10k FPS. */
        float fade_dt = dt_ticks;
        if (g_interp_subframe) {
            s_trail_accum_ticks += dt_ticks;
            if (s_trail_accum_ticks < 0.35f) {
                fade_dt = 0.0f;
            } else {
                fade_dt = s_trail_accum_ticks;
                if (fade_dt > 1.5f) fade_dt = 1.5f;
                s_trail_accum_ticks = 0.0f;
            }
        } else {
            s_trail_accum_ticks = 0.0f;
        }

        if (fade_dt > 0.0f) {
            float alpha_tick = 2.0f / 15.0f;
            if (cm == 2u) {
                uint32_t tbl = mem_r32(rend + 0x268u);
                if (tbl) {
                    uint16_t mapped = mem_r16(tbl + ((0xEu << 12) | 0x0FFFu) * 2u);
                    float a = (float)(15u - ((mapped >> 8) & 0xFu)) / 15.0f;
                    if (a >= 0.05f) alpha_tick = a;
                }
            } else {
                uint32_t tbl = mem_r32(rend + 0x26Cu);
                if (tbl) {
                    uint16_t mapped = mem_r16(tbl + ((0xEu << 12) | 0x0000u) * 2u);
                    float a = (float)((mapped >> 8) & 0xFu) / 15.0f;
                    if (a >= 0.05f) alpha_tick = a;
                }
            }
            float alpha_sub = (fade_dt == 1.0f) ? alpha_tick : (1.0f - powf(1.0f - alpha_tick, fade_dt));
            glDisable(GL_DEPTH_TEST);
            glDepthMask(GL_FALSE);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            Gpu2DVert q[4] = {
                { s_proj_l, s_proj_t, cr, cg, cb, alpha_sub, 0, 0, 0 },
                { s_proj_r, s_proj_t, cr, cg, cb, alpha_sub, 0, 0, 0 },
                { s_proj_r, s_proj_b, cr, cg, cb, alpha_sub, 0, 0, 0 },
                { s_proj_l, s_proj_b, cr, cg, cb, alpha_sub, 0, 0, 0 }
            };
            u2d_push_tri(q[0], q[1], q[2]);
            u2d_push_tri(q[0], q[2], q[3]);
            u2d_flush();
        }
    } else if (cm == 4u) {
        if (clear_white) { cr = cg = cb = 1.0f; }
        else if (fx->bg_pulse_active) { cr = fx->bg_pulse_r; cg = fx->bg_pulse_g; cb = fx->bg_pulse_b; }
        glClearColor(cr, cg, cb, 1.0f);
        glDepthMask(GL_TRUE);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    } else if (cm == 5u) {
        if (clear_white) { cr = cg = cb = 1.0f; }
        else { unpack_4k(mem_r32(rend + 0x290u), &cr, &cg, &cb); }
        glClearColor(cr, cg, cb, 1.0f);
        glDepthMask(GL_TRUE);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    } else {
        glDepthMask(GL_TRUE);
        glClear(GL_DEPTH_BUFFER_BIT);
    }
    *out_cr = cr; *out_cg = cg; *out_cb = cb;
}

/* Step authoritative clear-mode-4 BG pulse & post-fade counters (mirrors scene3d.c) */
static InterpRenderFx step_authoritative_render_fx(uint32_t rend) {
    InterpRenderFx fx;
    memset(&fx, 0, sizeof(fx));

    uint32_t cm = mem_r32(rend + 0x2A4u);
    if (cm == 4u) {
        uint32_t cb  = mem_r32(rend + 0x2A8u);
        uint8_t  dir = mem_r8(rend + 0x2ACu);
        if (dir) {
            cb++;
            if (cb == 15u) dir = 0;
        } else {
            cb--;
            if (cb == 0u) dir = 1;
        }
        mem_w32(rend + 0x2A8u, cb);
        mem_w8(rend + 0x2ACu, dir);

        uint32_t bg_col = mem_r32(rend + 0x290u) & 0x0FFFu;
        uint32_t lut = mem_r32(rend + 0x268u);
        uint16_t fill16 = mem_r8(rend + 0x299u) ? 0xFFFFu :
                          (lut ? mem_r16(lut + (((cb & 0xFu) << 12) | bg_col) * 2u) : (uint16_t)bg_col);
        fx.bg_pulse_active = true;
        unpack_4k(fill16, &fx.bg_pulse_r, &fx.bg_pulse_g, &fx.bg_pulse_b);
    }

    uint32_t fade_mode = mem_r32(rend + 0x29Cu);
    if (fade_mode >= 1u && fade_mode <= 4u) {
        uint32_t fade_val = mem_r32(rend + 0x2A0u) & 0xFu;
        bool     is_white = (fade_mode == 1u || fade_mode == 2u);
        /* Match ARM CRenderer3D::ApplyPostFade (0x1006E0D0):
         * 1=to white (step), 2=from white (15-step), 3=to black (15-step), 4=from black (step). */
        uint32_t level = (fade_mode == 2u || fade_mode == 3u) ? (15u - fade_val) : fade_val;
        uint32_t tbl   = mem_r32(rend + (is_white ? 0x26Cu : 0x268u));
        float alpha = 0.0f;
        if (tbl) {
            if (is_white) {
                uint16_t mapped = mem_r16(tbl + ((level << 12) | 0x0000u) * 2u);
                alpha = (float)((mapped >> 8) & 0xFu) / 15.0f;
            } else {
                uint16_t mapped = mem_r16(tbl + ((level << 12) | 0x0FFFu) * 2u);
                alpha = (float)(15u - ((mapped >> 8) & 0xFu)) / 15.0f;
            }
        }
        fx.fade_active = (alpha > 0.001f);
        fx.fade_white  = is_white;
        fx.fade_alpha  = alpha;

        uint32_t next_fv = mem_r32(rend + 0x2A0u) + 1u;
        if ((int32_t)next_fv > 15) {
            mem_w32(rend + 0x29Cu, 0u);
            mem_w32(rend + 0x2A0u, 0u);
        } else {
            mem_w32(rend + 0x2A0u, next_fv);
        }
    }

    interp_record_render_fx(&fx);
    return fx;
}

/* ================= Main Frame Render Entry (`0x1006F980`) ================= */

bool gl_renderer_render_display_list(Cpu *cpu, uint32_t rend) {
    if (!s_ready) return false;
    (void)cpu;

    InterpRenderFx fx;
    if (!g_interp_subframe) {
        fx = step_authoritative_render_fx(rend);

        /* In interactive high-FPS mode, defer actual GPU rendering to interp_render_frame()
         * so we never waste a GPU pass or double-darken Clear Mode 2/3 motion trails! */
        if (interp_is_active()) {
            s_clear_override = false;
            g_rt.gl_frame_ready = true;
            g_rt.frame_count++;
            g_rt.frame_dirty = true;
            return true;
        }
    } else {
        interp_get_subframe_fx(&fx);
    }

    uint64_t now_us = rt_now_us();
    float dt_ticks = 1.0f;
    if (g_interp_subframe) {
        if (s_last_gl_render_us > 0 && now_us > s_last_gl_render_us) {
            float period = (float)interp_get_period_us();
            dt_ticks = (float)(now_us - s_last_gl_render_us) / (period > 1000.0f ? period : 46875.0f);
            if (dt_ticks > 1.5f) dt_ticks = 1.5f;
        } else {
            dt_ticks = 0.0f;
        }
    } else {
        s_trail_accum_ticks = 0.0f;
    }
    s_last_gl_render_us = now_us;

    uint32_t cm          = mem_r32(rend + 0x2A4u);
    if (cm != 2u && cm != 3u) s_trail_accum_ticks = 0.0f;
    bool     clear_white = (mem_r8(rend + 0x299u) != 0);
    uint32_t lut_black   = mem_r32(rend + 0x268u);

    s_frame_fx        = fx;
    s_frame_lut_black = lut_black;
    s_frame_bloom_w1  = 0.0f;
    s_frame_bloom_w2  = 0.0f;

    /* ---- Retro 176x208 GPU FBO Mode (Vanilla / --software / F5) ---- */
    if (!g_cfg.hd_renderer) {
        ring2d_advance();
        p_glBindFramebuffer(GL_FRAMEBUFFER, s_fbo_retro);
        s_cur_vp_x = 0; s_cur_vp_y = 0; s_cur_vp_w = SCREEN_W; s_cur_vp_h = SCREEN_H;
        glViewport(0, 0, SCREEN_W, SCREEN_H);
        glDisable(GL_SCISSOR_TEST);
#ifndef SNAKES_GLES3
        glDisable(GL_MULTISAMPLE);
#endif
        float saved_l = s_proj_l, saved_r = s_proj_r, saved_t = s_proj_t, saved_b = s_proj_b;
        s_proj_l = 0.0f; s_proj_r = (float)SCREEN_W;
        s_proj_t = 0.0f; s_proj_b = (float)SCREEN_H;

        float cr, cg, cb;
        apply_clear_or_trail(rend, cm, clear_white, &fx, dt_ticks, &cr, &cg, &cb);
        draw_2d_cmd_list(g_gpu3d.bg_cmds, g_gpu3d.bg_cmds_cnt, lut_black, false);
        render_3d_scene_gpu(cr, cg, cb, true);
        draw_2d_cmd_list(g_gpu3d.fg_cmds, g_gpu3d.fg_cmds_cnt, lut_black, false);
        draw_fade_quad(&fx);

        s_proj_l = saved_l; s_proj_r = saved_r; s_proj_t = saved_t; s_proj_b = saved_b;
        p_glBindFramebuffer(GL_FRAMEBUFFER, 0);

        s_frame_is_retro = true;
        s_frame_uses_fbo = true;
        s_has_valid_gl_frame = true;
        g_rt.gl_frame_ready = true;
        s_clear_override = false;
        if (!g_interp_subframe) {
            g_rt.frame_count++;
            g_rt.frame_dirty = true;
        }
        return true;
    }

    /* ---- Native HD GPU Mode ---- */
    s_frame_is_retro = false;
    if (sanitize_msaa_req(g_cfg.msaa_samples) != s_requested_msaa) {
        create_fbos(s_fb_w, s_fb_h);
    }

    bool need_3d_fbo = g_gpu3d.has_3d || (cm == 2u) || (cm == 3u) || (cm == 0u);
    s_frame_uses_fbo = need_3d_fbo;

    if (!need_3d_fbo) {
        /* Pure 2D menu/splash frame: compute clear color and draw directly in present() (0 FBO binds!) */
        float cr = 0.0f, cg = 0.0f, cb = 0.0f;
        if (s_clear_override && cm == 1u && !clear_white) {
            cr = s_clear_ovr_r; cg = s_clear_ovr_g; cb = s_clear_ovr_b;
        } else if (clear_white) {
            cr = cg = cb = 1.0f;
        } else if (cm == 4u && fx.bg_pulse_active) {
            cr = fx.bg_pulse_r; cg = fx.bg_pulse_g; cb = fx.bg_pulse_b;
        } else if (cm == 5u) {
            unpack_4k(mem_r32(rend + 0x290u), &cr, &cg, &cb);
        }
        s_frame_clear_r = cr; s_frame_clear_g = cg; s_frame_clear_b = cb;
    } else {
        /* Render 3D scene (+ any z>0 background 2D) into MSAA FBO, then resolve ONCE + bloom */
        if (g_gpu3d.bg_cmds_cnt > 0 || cm == 2u || cm == 3u) {
            ring2d_advance();
        }
        p_glBindFramebuffer(GL_FRAMEBUFFER, s_fbo_msaa);
        s_cur_vp_x = 0; s_cur_vp_y = 0; s_cur_vp_w = s_fb_w; s_cur_vp_h = s_fb_h;
        glViewport(0, 0, s_fb_w, s_fb_h);
        update_projection_for(s_fb_w, s_fb_h);
        glDisable(GL_SCISSOR_TEST);
#ifndef SNAKES_GLES3
        if (s_msaa_samples >= 2) glEnable(GL_MULTISAMPLE);
        else glDisable(GL_MULTISAMPLE);
#endif
        float cr, cg, cb;
        apply_clear_or_trail(rend, cm, clear_white, &fx, dt_ticks, &cr, &cg, &cb);
        s_frame_clear_r = cr; s_frame_clear_g = cg; s_frame_clear_b = cb;

        apply_base_scissor_cur(true);
        if (g_gpu3d.bg_cmds_cnt > 0) {
            draw_2d_cmd_list(g_gpu3d.bg_cmds, g_gpu3d.bg_cmds_cnt, lut_black, true);
        }
        render_3d_scene_gpu(cr, cg, cb, false);

        /* Single MSAA resolve per frame (skipped entirely on 0x MSAA zero-copy FBO!) */
        if (s_fbo_msaa != s_fbo_resolve) {
            glDisable(GL_SCISSOR_TEST);
            p_glBindFramebuffer(GL_READ_FRAMEBUFFER, s_fbo_msaa);
            p_glBindFramebuffer(GL_DRAW_FRAMEBUFFER, s_fbo_resolve);
            p_glBlitFramebuffer(0, 0, s_fb_w, s_fb_h, 0, 0, s_fb_w, s_fb_h,
                                GL_COLOR_BUFFER_BIT, GL_NEAREST);
#ifdef SNAKES_GLES3
            if (cm != 0u && cm != 2u && cm != 3u) {
                static const GLenum kInvMsaa[2] = { GL_COLOR_ATTACHMENT0, GL_DEPTH_ATTACHMENT };
                glInvalidateFramebuffer(GL_READ_FRAMEBUFFER, 2, kInvMsaa);
            }
#endif
        } else {
#ifdef SNAKES_GLES3
            static const GLenum kInvDepth[1] = { GL_DEPTH_ATTACHMENT };
            glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, kInvDepth);
#endif
        }

        /* Dual-scale 3D neon bloom (purely on 3D geometry, never blurs 2D HUD) */
        bool bloom_eligible = g_cfg.hd_bloom && g_gpu3d.has_3d && !clear_white && cm != 3u &&
                              s_sh.prog_bloom_extract && s_sh.prog_bloom_blur &&
                              s_bloom_fbo[0] && s_bloom_fbo[1] && s_bloom_w > 0 && s_bloom_h > 0;
        if (bloom_eligible) {
            run_bloom_passes();
            s_frame_bloom_w1 = g_cfg.hd_shaders ? 0.36f : 0.44f;
            s_frame_bloom_w2 = (g_cfg.hd_shaders && s_bloom2_tex[0]) ? 0.30f : 0.0f;
        }
        p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    if (!s_checked_err) {
        GLenum err = glGetError();
        if (err != GL_NO_ERROR) GL_LOG("[GL WARN] first frame glGetError() = 0x%X\n", err);
        s_checked_err = true;
    }

    s_has_valid_gl_frame = true;
    g_rt.gl_frame_ready = true;
    s_clear_override = false;
    if (!g_interp_subframe) {
        g_rt.frame_count++;
        g_rt.frame_dirty = true;
    }
    return true;
}

/* ================= Composite Helper (Present to Target FBO) ================= */

static void composite_hd_to_bound_fbo(int vp_x, int vp_y_gl, int vp_w, int vp_h) {
    ring2d_advance();
    s_cur_vp_x = vp_x; s_cur_vp_y = vp_y_gl; s_cur_vp_w = vp_w; s_cur_vp_h = vp_h;
    glViewport(vp_x, vp_y_gl, vp_w, vp_h);
    update_projection_for(vp_w, vp_h);

    if (s_frame_uses_fbo) {
        /* Fused Scene + Bloom1 + Bloom2 screen-blend present in 1 fullscreen pass */
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glDisable(GL_BLEND);

        p_glUseProgram(s_sh.prog_present);
        p_glUniform2f(s_sh.pres_bloom_weights, s_frame_bloom_w1, s_frame_bloom_w2);

        p_glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, s_tex_resolve);
        if (s_frame_bloom_w1 > 0.001f) {
            p_glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, s_bloom_tex[0] ? s_bloom_tex[0] : s_tex_resolve);
        }
        if (s_frame_bloom_w2 > 0.001f) {
            p_glActiveTexture(GL_TEXTURE2);
            glBindTexture(GL_TEXTURE_2D, s_bloom2_tex[0] ? s_bloom2_tex[0] : s_tex_resolve);
        }
        p_glActiveTexture(GL_TEXTURE0);

        p_glBindVertexArray(s_vao_fs);
        glDrawArrays(GL_TRIANGLES, 0, 6);

        /* Foreground 2D HUD / menus / text / sprites directly on target */
        if (g_gpu3d.fg_cmds_cnt > 0) {
            apply_base_scissor_cur(true);
            draw_2d_cmd_list(g_gpu3d.fg_cmds, g_gpu3d.fg_cmds_cnt, s_frame_lut_black, true);
        }
    } else {
        /* Pure 2D menu / splash frame: direct clear + BG + FG 2D */
        if (s_frame_clear_r > 0.001f || s_frame_clear_g > 0.001f || s_frame_clear_b > 0.001f) {
            apply_base_scissor_cur(true);
            glClearColor(s_frame_clear_r, s_frame_clear_g, s_frame_clear_b, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);
        }
        apply_base_scissor_cur(true);
        if (g_gpu3d.bg_cmds_cnt > 0) {
            draw_2d_cmd_list(g_gpu3d.bg_cmds, g_gpu3d.bg_cmds_cnt, s_frame_lut_black, true);
        }
        if (g_gpu3d.fg_cmds_cnt > 0) {
            draw_2d_cmd_list(g_gpu3d.fg_cmds, g_gpu3d.fg_cmds_cnt, s_frame_lut_black, true);
        }
    }

    draw_fade_quad(&s_frame_fx);
}

/* ================= Optional Compact FPS / Frame-Time HUD ================= */

static void draw_fps_overlay(int dst_x, int dst_y_gl, int dst_w, int dst_h) {
    uint64_t now_ns = SDL_GetTicksNS();
    if (s_fps_win_start_ns == 0) {
        s_fps_win_start_ns = now_ns;
        s_fps_win_frames   = 0;
    }
    s_fps_win_frames++;

    uint64_t dt_ns = (now_ns > s_fps_win_start_ns) ? (now_ns - s_fps_win_start_ns) : 0ull;
    if (s_fps_label[0] == '\0' || dt_ns >= 250000000ull) {
        if (dt_ns > 0 && s_fps_win_frames > 0) {
            double elapsed_ms = (double)dt_ns * 1e-6;
            double fps = (double)s_fps_win_frames * 1000.0 / elapsed_ms;
            double avg_ms = elapsed_ms / (double)s_fps_win_frames;
            if (avg_ms < 1.0) {
                snprintf(s_fps_label, sizeof(s_fps_label), "%d FPS  %.2fms",
                         (int)(fps + 0.5), avg_ms);
            } else {
                snprintf(s_fps_label, sizeof(s_fps_label), "%d FPS  %.1fms",
                         (int)(fps + 0.5), avg_ms);
            }
        } else {
            snprintf(s_fps_label, sizeof(s_fps_label), "-- FPS");
        }
        s_fps_win_start_ns = now_ns;
        s_fps_win_frames   = 0;
    }

    int len = (int)strlen(s_fps_label);
    if (len <= 0 || len > 31) return;
    uint16_t u16[32];
    for (int i = 0; i < len; i++) u16[i] = (uint16_t)(unsigned char)s_fps_label[i];

    s_cur_vp_x = dst_x; s_cur_vp_y = dst_y_gl; s_cur_vp_w = dst_w; s_cur_vp_h = dst_h;
    glViewport(dst_x, dst_y_gl, dst_w, dst_h);
    update_projection_for(dst_w, dst_h);

    bool use_hd = g_cfg.hd_renderer && g_cfg.hd_font && gl_text_is_ft_ready();
    float text_w = 0.0f;
    if (use_hd) {
        for (int i = 0; i < len; i++) text_w += gl_text_get_glyph(1, u16[i])->adv;
    } else {
        for (int i = 0; i < len; i++) text_w += (float)font_char_advance(u16[i], 1);
    }

    float pill_w = text_w + 10.0f;
    float pill_h = 12.0f;
    float cx = (s_proj_l + s_proj_r) * 0.5f;
    float x0 = cx - pill_w * 0.5f;
    float x1 = cx + pill_w * 0.5f;

    AndroidSafeInsets fps_ins;
    android_bridge_get_safe_insets(&fps_ins);
    float bot_safe_v = (dst_h > 0) ? ((float)fps_ins.bottom * (s_proj_b - s_proj_t) / (float)dst_h) : 0.0f;
    float y1 = s_proj_b - 2.5f - bot_safe_v;
    float y0 = y1 - pill_h;

    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    Gpu2DVert bg[4] = {
        { x0, y0, 0.02f, 0.05f, 0.08f, 0.74f, 0, 0, 0 },
        { x1, y0, 0.02f, 0.05f, 0.08f, 0.74f, 0, 0, 0 },
        { x1, y1, 0.02f, 0.05f, 0.08f, 0.74f, 0, 0, 0 },
        { x0, y1, 0.02f, 0.05f, 0.08f, 0.74f, 0, 0, 0 }
    };
    u2d_push_tri(bg[0], bg[1], bg[2]);
    u2d_push_tri(bg[0], bg[2], bg[3]);
    u2d_push_line(x0, y0, x1, y0, 0.55f, 0.15f, 0.90f, 0.78f, 0.55f);
    u2d_push_line(x1, y0, x1, y1, 0.55f, 0.15f, 0.90f, 0.78f, 0.55f);
    u2d_push_line(x1, y1, x0, y1, 0.55f, 0.15f, 0.90f, 0.78f, 0.55f);
    u2d_push_line(x0, y1, x0, y0, 0.55f, 0.15f, 0.90f, 0.78f, 0.55f);
    u2d_flush();

    draw_text_batched(u16, len, 1, 0, x0, pill_w, y0, pill_h, 0.0f, 0.52f, 1.0f, 0.86f, true);
    flush_all_2d();
}

/* ================= Native 2D Pixel-Space UI Primitives (Touch Controls) ================= */
static float s_ui_saved_l, s_ui_saved_r, s_ui_saved_t, s_ui_saved_b;
static bool  s_ui_active = false;

void gl_ui_begin(int win_w, int win_h) {
    if (!s_ready || win_w <= 0 || win_h <= 0) return;
    flush_all_2d();
    s_ui_saved_l = s_proj_l; s_ui_saved_r = s_proj_r;
    s_ui_saved_t = s_proj_t; s_ui_saved_b = s_proj_b;
    s_proj_l = 0.0f; s_proj_r = (float)win_w;
    s_proj_t = 0.0f; s_proj_b = (float)win_h;
    s_cur_vp_x = 0; s_cur_vp_y = 0; s_cur_vp_w = win_w; s_cur_vp_h = win_h;
    glViewport(0, 0, win_w, win_h);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    s_ui_active = true;
}

void gl_ui_end(void) {
    if (!s_ui_active) return;
    flush_all_2d();
    s_proj_l = s_ui_saved_l; s_proj_r = s_ui_saved_r;
    s_proj_t = s_ui_saved_t; s_proj_b = s_ui_saved_b;
    s_ui_active = false;
}

float gl_ui_virt_scale(int win_w, int win_h) {
    if (win_w <= 0 || win_h <= 0) return 1.0f;
    float pl, pr, pt, pb;
    gl_renderer_get_proj_rect(win_w, win_h, &pl, &pr, &pt, &pb);
    float span_x = pr - pl;
    return (span_x > 1.0f) ? ((float)win_w / span_x) : 1.0f;
}

void gl_ui_fill_poly(const float *xy, int count, float r, float g, float b, float a, bool cyber_sheen) {
    if (!s_ui_active || !xy || count < 3 || a <= 0.002f) return;
    float cx = 0.0f, cy = 0.0f;
    float ymin = xy[1], ymax = xy[1];
    for (int i = 0; i < count; i++) {
        float px = xy[i * 2 + 0], py = xy[i * 2 + 1];
        cx += px; cy += py;
        if (py < ymin) ymin = py;
        if (py > ymax) ymax = py;
    }
    cx /= (float)count; cy /= (float)count;
    float span = ymax - ymin;
    float inv_span = (span > 1.0f) ? (1.0f / span) : 0.0f;
    float mat = (cyber_sheen && g_cfg.hd_renderer && g_cfg.hd_shaders) ? 6.0f : 0.0f;

    Gpu2DVert vc = { cx, cy, r, g, b, a, 0.0f, (cy - ymin) * inv_span, mat };
    for (int i = 0; i < count; i++) {
        int j = (i + 1) % count;
        float x0 = xy[i * 2 + 0], y0 = xy[i * 2 + 1];
        float x1 = xy[j * 2 + 0], y1 = xy[j * 2 + 1];
        Gpu2DVert v0 = { x0, y0, r, g, b, a, 1.0f, (y0 - ymin) * inv_span, mat };
        Gpu2DVert v1 = { x1, y1, r, g, b, a, 1.0f, (y1 - ymin) * inv_span, mat };
        u2d_push_tri(vc, v0, v1);
    }
}

void gl_ui_stroke_poly(const float *xy, int count, float thickness, float r, float g, float b, float a) {
    if (!s_ui_active || !xy || count < 3 || count > 32 || thickness <= 0.05f || a <= 0.002f) return;
    float half_t = thickness * 0.5f;
    float ox[32], oy[32], ix[32], iy[32];

    for (int i = 0; i < count; i++) {
        int prev = (i + count - 1) % count;
        int next = (i + 1) % count;
        float px = xy[i * 2 + 0], py = xy[i * 2 + 1];
        float d0x = px - xy[prev * 2 + 0], d0y = py - xy[prev * 2 + 1];
        float d1x = xy[next * 2 + 0] - px, d1y = xy[next * 2 + 1] - py;
        float l0 = sqrtf(d0x * d0x + d0y * d0y);
        float l1 = sqrtf(d1x * d1x + d1y * d1y);
        if (l0 < 1e-4f || l1 < 1e-4f) {
            ox[i] = ix[i] = px; oy[i] = iy[i] = py;
            continue;
        }
        d0x /= l0; d0y /= l0; d1x /= l1; d1y /= l1;
        float n0x = -d0y, n0y = d0x;
        float n1x = -d1y, n1y = d1x;
        float mx = n0x + n1x, my = n0y + n1y;
        float mlen = sqrtf(mx * mx + my * my);
        if (mlen < 1e-3f) { mx = n0x; my = n0y; }
        else { mx /= mlen; my /= mlen; }
        float denom = mx * n0x + my * n0y;
        float scale = (fabsf(denom) > 0.35f) ? (half_t / denom) : (half_t * 1.6f);
        if (scale >  half_t * 2.1f) scale =  half_t * 2.1f;
        if (scale < -half_t * 2.1f) scale = -half_t * 2.1f;
        ox[i] = px + mx * scale; oy[i] = py + my * scale;
        ix[i] = px - mx * scale; iy[i] = py - my * scale;
    }

    for (int i = 0; i < count; i++) {
        int j = (i + 1) % count;
        Gpu2DVert a0 = { ox[i], oy[i], r, g, b, a, 0, 0, 0 };
        Gpu2DVert a1 = { ox[j], oy[j], r, g, b, a, 0, 0, 0 };
        Gpu2DVert b1 = { ix[j], iy[j], r, g, b, a, 0, 0, 0 };
        Gpu2DVert b0 = { ix[i], iy[i], r, g, b, a, 0, 0, 0 };
        u2d_push_tri(a0, a1, b1);
        u2d_push_tri(a0, b1, b0);
    }
}

void gl_ui_stroke_polyline(const float *xy, int count, float thickness, float r, float g, float b, float a) {
    if (!s_ui_active || !xy || count < 2 || count > 32 || thickness <= 0.05f || a <= 0.002f) return;
    float half_t = thickness * 0.5f;
    float ox[32], oy[32], ix[32], iy[32];

    for (int i = 0; i < count; i++) {
        float px = xy[i * 2 + 0], py = xy[i * 2 + 1];
        float n0x = 0.0f, n0y = 0.0f, n1x = 0.0f, n1y = 0.0f;
        bool has0 = false, has1 = false;
        if (i > 0) {
            float dx = px - xy[(i - 1) * 2 + 0], dy = py - xy[(i - 1) * 2 + 1];
            float len = sqrtf(dx * dx + dy * dy);
            if (len > 1e-4f) { n0x = -dy / len; n0y = dx / len; has0 = true; }
        }
        if (i + 1 < count) {
            float dx = xy[(i + 1) * 2 + 0] - px, dy = xy[(i + 1) * 2 + 1] - py;
            float len = sqrtf(dx * dx + dy * dy);
            if (len > 1e-4f) { n1x = -dy / len; n1y = dx / len; has1 = true; }
        }
        if (has0 && has1) {
            float mx = n0x + n1x, my = n0y + n1y;
            float mlen = sqrtf(mx * mx + my * my);
            if (mlen < 1e-3f) { mx = n0x; my = n0y; }
            else { mx /= mlen; my /= mlen; }
            float denom = mx * n0x + my * n0y;
            float scale = (fabsf(denom) > 0.35f) ? (half_t / denom) : (half_t * 1.6f);
            if (scale >  half_t * 2.1f) scale =  half_t * 2.1f;
            if (scale < -half_t * 2.1f) scale = -half_t * 2.1f;
            ox[i] = px + mx * scale; oy[i] = py + my * scale;
            ix[i] = px - mx * scale; iy[i] = py - my * scale;
        } else if (has0) {
            ox[i] = px + n0x * half_t; oy[i] = py + n0y * half_t;
            ix[i] = px - n0x * half_t; iy[i] = py - n0y * half_t;
        } else if (has1) {
            ox[i] = px + n1x * half_t; oy[i] = py + n1y * half_t;
            ix[i] = px - n1x * half_t; iy[i] = py - n1y * half_t;
        } else {
            ox[i] = ix[i] = px; oy[i] = iy[i] = py;
        }
    }

    for (int i = 0; i + 1 < count; i++) {
        int j = i + 1;
        Gpu2DVert a0 = { ox[i], oy[i], r, g, b, a, 0, 0, 0 };
        Gpu2DVert a1 = { ox[j], oy[j], r, g, b, a, 0, 0, 0 };
        Gpu2DVert b1 = { ix[j], iy[j], r, g, b, a, 0, 0, 0 };
        Gpu2DVert b0 = { ix[i], iy[i], r, g, b, a, 0, 0, 0 };
        u2d_push_tri(a0, a1, b1);
        u2d_push_tri(a0, b1, b0);
    }
}

void gl_ui_fill_rect(float x0, float y0, float x1, float y1, float r, float g, float b, float a) {
    if (!s_ui_active || a <= 0.002f) return;
    Gpu2DVert v0 = { x0, y0, r, g, b, a, 0, 0, 0 };
    Gpu2DVert v1 = { x1, y0, r, g, b, a, 0, 0, 0 };
    Gpu2DVert v2 = { x1, y1, r, g, b, a, 0, 0, 0 };
    Gpu2DVert v3 = { x0, y1, r, g, b, a, 0, 0, 0 };
    u2d_push_tri(v0, v1, v2);
    u2d_push_tri(v0, v2, v3);
}

void gl_ui_gradient_rect_h(float x0, float y0, float x1, float y1,
                           float r, float g, float b, float a_left, float a_right) {
    if (!s_ui_active) return;
    Gpu2DVert v0 = { x0, y0, r, g, b, a_left,  0, 0, 0 };
    Gpu2DVert v1 = { x1, y0, r, g, b, a_right, 0, 0, 0 };
    Gpu2DVert v2 = { x1, y1, r, g, b, a_right, 0, 0, 0 };
    Gpu2DVert v3 = { x0, y1, r, g, b, a_left,  0, 0, 0 };
    u2d_push_tri(v0, v1, v2);
    u2d_push_tri(v0, v2, v3);
}

void gl_ui_line(float x0, float y0, float x1, float y1, float thickness, float r, float g, float b, float a) {
    if (!s_ui_active || thickness <= 0.05f || a <= 0.002f) return;
    u2d_push_line(x0, y0, x1, y1, thickness, r, g, b, a);
}

void gl_ui_radial_glow(float cx, float cy, float radius, float r, float g, float b, float a) {
    if (!s_ui_active || radius <= 0.5f || a <= 0.002f) return;
    const int segs = 20;
    Gpu2DVert vc = { cx, cy, r, g, b, a, 0, 0, 0 };
    for (int i = 0; i < segs; i++) {
        float ang0 = (float)i * (6.283185307f / (float)segs);
        float ang1 = (float)(i + 1) * (6.283185307f / (float)segs);
        Gpu2DVert v0 = { cx + cosf(ang0) * radius, cy + sinf(ang0) * radius, r, g, b, 0.0f, 0, 0, 0 };
        Gpu2DVert v1 = { cx + cosf(ang1) * radius, cy + sinf(ang1) * radius, r, g, b, 0.0f, 0, 0, 0 };
        u2d_push_tri(vc, v0, v1);
    }
}

void gl_ui_text_centered(const char *ascii, float cx, float cy, float px_height,
                         float r, float g, float b, float a) {
    if (!s_ui_active || !ascii || ascii[0] == '\0' || px_height <= 1.0f || a <= 0.002f) return;
    uint16_t u16[48];
    int len = (int)i18n_utf8_to_u16(ascii, u16, 48u);
    if (len <= 0) return;

    if (g_cfg.hd_renderer && g_cfg.hd_font && gl_text_is_ft_ready()) {
        const int style = 2;
        const float cap_ref = 11.88f;
        float sc = px_height / cap_ref;
        float total_w = 0.0f;
        for (int i = 0; i < len; i++) {
            total_w += gl_text_get_glyph(style, u16[i])->adv * sc;
        }
        float x = cx - total_w * 0.5f;
        float base_y = cy + px_height * 0.5f;
        GLuint atlas = gl_text_atlas_tex();

        if (g_cfg.hd_shaders && (r + g + b >= 0.30f)) {
            float sh_x = px_height * (0.55f / 7.8f);
            float sh_y = px_height * (0.65f / 7.8f);
            float sx = x;
            for (int i = 0; i < len; i++) {
                const GlAtlasGlyph *ag = gl_text_get_glyph(style, u16[i]);
                if (ag->bw > 0.0f && ag->bh > 0.0f) {
                    float gx0 = sx + ag->bl * sc + sh_x;
                    float gy0 = base_y - ag->bt * sc + sh_y;
                    t2d_push_quad(atlas, 3, gx0, gy0, gx0 + ag->bw * sc, gy0 + ag->bh * sc,
                                  ag->u0, ag->v0, ag->u1, ag->v1, 0.0f, 0.0f, 0.04f, 0.72f * a);
                }
                sx += ag->adv * sc;
            }
        }
        for (int i = 0; i < len; i++) {
            const GlAtlasGlyph *ag = gl_text_get_glyph(style, u16[i]);
            if (ag->bw > 0.0f && ag->bh > 0.0f) {
                float gx0 = x + ag->bl * sc;
                float gy0 = base_y - ag->bt * sc;
                t2d_push_quad(atlas, 3, gx0, gy0, gx0 + ag->bw * sc, gy0 + ag->bh * sc,
                              ag->u0, ag->v0, ag->u1, ag->v1, r, g, b, a);
            }
            x += ag->adv * sc;
        }
        return;
    }

    const int style = 1;
    float sc = px_height / 7.5f;
    if (sc < 1.0f) sc = 1.0f;
    int total_adv = 0;
    for (int i = 0; i < len; i++) {
        total_adv += font_char_advance(u16[i], style);
    }
    float x = cx - ((float)total_adv * sc) * 0.5f;
    float top_y = cy - (8.0f * sc) * 0.5f;
    for (int i = 0; i < len; i++) {
        uint16_t ch = u16[i];
        const BitmapGlyph *bg = font_get_glyph(ch);
        const BitmapGlyph *bo = font_get_bold_override(ch);
        for (int ry = 0; ry < 9; ry++) {
            uint8_t bits = bo ? bo->rows[ry] : bg->rows[ry];
            if (!bits) continue;
            uint16_t row = (!bo) ? ((uint16_t)bits | ((uint16_t)bits >> 1)) : (uint16_t)bits;
            for (int rx = 0; rx < 8; rx++) {
                if (row & (0x80u >> rx)) {
                    float px0 = x + (float)rx * sc;
                    float py0 = top_y + (float)ry * sc;
                    gl_ui_fill_rect(px0, py0, px0 + sc, py0 + sc, r, g, b, a);
                }
            }
        }
        x += (float)font_char_advance(ch, style) * sc;
    }
}

/* ================= Presentation & Screenshot ================= */

void gl_renderer_present(int win_w, int win_h, const uint32_t *sw_rgba, bool use_gl_frame) {
    if (!s_ready || win_w <= 0 || win_h <= 0) return;
    (void)sw_rgba;
    (void)use_gl_frame;

    p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, win_w, win_h);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);

    int dst_x = 0, dst_y_gl = 0, dst_w = win_w, dst_h = win_h;
    if (s_present_w > 0 && s_present_h > 0) {
        dst_x = s_present_x;
        dst_w = s_present_w;
        dst_h = s_present_h;
        dst_y_gl = win_h - (s_present_y + s_present_h);
        if (dst_x < 0) dst_x = 0;
        if (dst_y_gl < 0) dst_y_gl = 0;
        if (dst_x + dst_w > win_w) dst_w = win_w - dst_x;
        if (dst_y_gl + dst_h > win_h) dst_h = win_h - dst_y_gl;
        if (dst_w <= 0 || dst_h <= 0) {
            dst_x = 0; dst_y_gl = 0; dst_w = win_w; dst_h = win_h;
        }
    }

    /* Skip full-window FBO 0 clear when opaque fullscreen present shader covers every pixel */
    bool full_opaque_cover = s_has_valid_gl_frame && !s_frame_is_retro && s_frame_uses_fbo &&
                             dst_x == 0 && dst_y_gl == 0 && dst_w == win_w && dst_h == win_h;
    if (!full_opaque_cover) {
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
    }

    float saved_l = s_proj_l, saved_r = s_proj_r, saved_t = s_proj_t, saved_b = s_proj_b;

    if (s_has_valid_gl_frame) {
        if (s_frame_is_retro) {
            /* Crisp nearest-neighbor 4:5 presentation of 176x208 retro GPU FBO */
            const float orig_aspect = (float)SCREEN_W / (float)SCREEN_H;
            float aspect = (float)dst_w / (float)(dst_h > 0 ? dst_h : 1);
            int rx = dst_x, ry = dst_y_gl, rw = dst_w, rh = dst_h;
            if (aspect >= orig_aspect) {
                rw = (int)roundf((float)dst_h * orig_aspect);
                rx = dst_x + (dst_w - rw) / 2;
            } else {
                rh = (int)roundf((float)dst_w / orig_aspect);
                ry = dst_y_gl + (dst_h - rh) / 2;
            }
            glViewport(rx, ry, rw, rh);
            p_glUseProgram(s_sh.prog_present);
            p_glUniform2f(s_sh.pres_bloom_weights, 0.0f, 0.0f);
            p_glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, s_tex_retro);
            p_glBindVertexArray(s_vao_fs);
            glDrawArrays(GL_TRIANGLES, 0, 6);
            ring2d_advance();
        } else {
            composite_hd_to_bound_fbo(dst_x, dst_y_gl, dst_w, dst_h);
        }
    } else {
        ring2d_advance();
    }

    if (g_cfg.show_fps) {
        draw_fps_overlay(dst_x, dst_y_gl, dst_w, dst_h);
    }

    s_proj_l = saved_l; s_proj_r = saved_r; s_proj_t = saved_t; s_proj_b = saved_b;
    touch_controls_render(win_w, win_h);
    pc_send_game_render_qr_overlay(win_w, win_h);
}

static bool write_fbo_ppm(GLuint read_fbo, int w, int h, const char *path) {
    if (!s_ready || w <= 0 || h <= 0) return false;
    uint8_t *rgba = (uint8_t *)malloc((size_t)(w * h) * 4u);
    if (!rgba) return false;
    p_glBindFramebuffer(GL_READ_FRAMEBUFFER, read_fbo);
    glFinish();
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    p_glBindFramebuffer(GL_FRAMEBUFFER, 0);

    FILE *f = fopen(path, "wb");
    if (!f) { free(rgba); return false; }
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    uint8_t *row_rgb = (uint8_t *)malloc((size_t)w * 3u);
    if (!row_rgb) { fclose(f); free(rgba); return false; }
    for (int y = h - 1; y >= 0; y--) {
        const uint8_t *src = rgba + (size_t)y * (size_t)w * 4u;
        for (int x = 0; x < w; x++) {
            row_rgb[x * 3 + 0] = src[x * 4 + 0];
            row_rgb[x * 3 + 1] = src[x * 4 + 1];
            row_rgb[x * 3 + 2] = src[x * 4 + 2];
        }
        fwrite(row_rgb, 1, (size_t)w * 3u, f);
    }
    free(row_rgb);
    fclose(f);
    free(rgba);
    return true;
}

bool gl_renderer_dump_ppm(const char *path) {
    if (!s_ready) return false;
    if (s_frame_is_retro) {
        return s_fbo_retro ? write_fbo_ppm(s_fbo_retro, SCREEN_W, SCREEN_H, path) : false;
    }

    /* Lazily create dump FBO so headless dumps capture full Scene + Bloom + 2D HUD + Fade */
    if (!s_fbo_dump || s_dump_w != s_fb_w || s_dump_h != s_fb_h) {
        destroy_dump_fbo();
        glGenTextures(1, &s_tex_dump);
        glBindTexture(GL_TEXTURE_2D, s_tex_dump);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, s_fb_w, s_fb_h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        p_glGenFramebuffers(1, &s_fbo_dump);
        p_glBindFramebuffer(GL_FRAMEBUFFER, s_fbo_dump);
        p_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_tex_dump, 0);
        if (p_glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            destroy_dump_fbo();
            p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
            return false;
        }
        s_dump_w = s_fb_w; s_dump_h = s_fb_h;
    }

    p_glBindFramebuffer(GL_FRAMEBUFFER, s_fbo_dump);
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    float saved_l = s_proj_l, saved_r = s_proj_r, saved_t = s_proj_t, saved_b = s_proj_b;
    composite_hd_to_bound_fbo(0, 0, s_fb_w, s_fb_h);
    s_proj_l = saved_l; s_proj_r = saved_r; s_proj_t = saved_t; s_proj_b = saved_b;
    p_glBindFramebuffer(GL_FRAMEBUFFER, 0);

    return write_fbo_ppm(s_fbo_dump, s_fb_w, s_fb_h, path);
}

bool gl_renderer_dump_window_ppm(int w, int h, const char *path) {
    return write_fbo_ppm(0, w, h, path);
}
