#ifndef SNAKES_GL_SHADERS_H
#define SNAKES_GL_SHADERS_H

#include "gl_procs.h"

typedef struct GlShaders {
    /* Native float32 3D opaque mesh shader (GPU transform, lighting, cyber-glass, fog) */
    GLuint prog_mesh3d;
    GLint  m3d_view_proj;
    GLint  m3d_world_offsets;  /* vec3[49] indexed by gl_InstanceID */
    GLint  m3d_depth_params;   /* (A, B, zNear, primaryCopy) */
    GLint  m3d_light_dir;      /* (lx, ly, lz, intensity) */
    GLint  m3d_fog_color;      /* (r, g, b, fog_mode: 0=off, 1=HD smooth, 2=retro 16-step) */
    GLint  m3d_fog_params;     /* (std_start, std_end, em_start, em_end) */
    GLint  m3d_retro_fog;      /* (near_z, fog_range, fog_scale, 0) */
    GLint  m3d_hd_shaders;

    /* Native float32 3D screen-expanded AA neon line shader */
    GLuint prog_line3d;
    GLint  l3d_view_proj;
    GLint  l3d_world_offsets;  /* vec3[49] indexed by gl_InstanceID */
    GLint  l3d_depth_params;   /* (A, B, zNear, 0) */
    GLint  l3d_viewport;       /* (vp_w_px, vp_h_px, virt_w, virt_h) */
    GLint  l3d_fog_color;
    GLint  l3d_fog_params;
    GLint  l3d_retro_fog;
    GLint  l3d_hd_shaders;

    /* Native float32 3D plasma orb particle shader */
    GLuint prog_point3d;
    GLint  p3d_view_proj;
    GLint  p3d_world_offset;
    GLint  p3d_depth_params;
    GLint  p3d_virt_size;      /* (virt_w, virt_h) */
    GLint  p3d_fog_color;
    GLint  p3d_fog_params;
    GLint  p3d_retro_fog;
    GLint  p3d_hd_shaders;

    /* 2D UI / HUD / Vector / Touch controls colored geometry */
    GLuint prog_ui2d;
    GLint  u2d_proj;
    GLint  u2d_hd_shaders;

    /* Batched 2D textured quads (sprites & FreeType glyph atlas with per-vertex tint) */
    GLuint prog_tex2d;
    GLint  t2d_proj;
    GLint  t2d_sam;
    GLint  t2d_mode;
    GLint  t2d_filter;

    /* Bloom bright-pass extract & separable Gaussian blur */
    GLuint prog_bloom_extract;
    GLint  bext_sam;

    GLuint prog_bloom_blur;
    GLint  bblur_sam;
    GLint  bblur_step;

    /* Fused final present + dual-scale screen-blended bloom composite */
    GLuint prog_present;
    GLint  pres_scene_sam;
    GLint  pres_bloom1_sam;
    GLint  pres_bloom2_sam;
    GLint  pres_bloom_weights; /* (w1, w2) */
} GlShaders;

bool gl_shaders_init(GlShaders *sh);
void gl_shaders_destroy(GlShaders *sh, bool delete_gl_objects);
bool gl_shaders_valid(const GlShaders *sh);

#endif /* SNAKES_GL_SHADERS_H */
