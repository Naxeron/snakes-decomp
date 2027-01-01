#ifndef SNAKES_GL_GPU3D_H
#define SNAKES_GL_GPU3D_H

#include "../decomp/snakes_types.h"
#include "../decomp/camera3d.h"
#include "../decomp/mesh3d.h"
#include "../decomp/arena.h"
#include <stdbool.h>
#include <stdint.h>

/* ================= Compact GPU Vertex Layouts (match gl_shaders.c) ================= */

/* 32-byte compact 3D mesh vertex (half cache-line; 43% smaller than float14) */
typedef struct Gpu3DVert {
    float    px, py, pz;           /* +0  (12B) loc 0: 3x GL_FLOAT */
    int16_t  nx, ny, nz, _pad0;    /* +12 (8B)  loc 1: 3x GL_SHORT, normalized */
    uint8_t  r, g, b, a;           /* +20 (4B)  loc 2: 4x GL_UNSIGNED_BYTE, normalized */
    int16_t  fx_u, fx_v;           /* +24 (4B)  loc 3: 2x GL_SHORT, normalized */
    uint8_t  mat_id, fog_kind;     /* +28 (4B)  loc 4: 4x GL_UNSIGNED_BYTE, unnormalized */
    uint8_t  hi_enc, _pad1;        /* hi_enc: 100=1.0x, 150=1.5x, 200=2.0x */
} Gpu3DVert;

_Static_assert(sizeof(Gpu3DVert) == 32, "Gpu3DVert must be 32 bytes");

typedef struct Gpu3DLineVert {
    float ax, ay, az;              /* loc 0: endpoint A world pos */
    float bx, by, bz;              /* loc 1: endpoint B world pos */
    float r, g, b, a;              /* loc 2: RGBA color */
    float end_sel, side, width_virt, z_bias; /* loc 3: line expansion params */
    float fog_kind;                /* loc 4: 0=std fog, 1=emissive */
} Gpu3DLineVert;

typedef struct Gpu3DPointVert {
    float px, py, pz;              /* loc 0: world pos */
    float r, g, b, a;              /* loc 1: RGBA color */
    float u, v, rad_virt, z_bias;  /* loc 2: quad corner UV + radius */
} Gpu3DPointVert;

typedef struct Gpu2DVert {
    float x, y;                    /* loc 0: virtual screen pos */
    float r, g, b, a;              /* loc 1: RGBA color */
    float fx_u, fx_v, fx_mat;      /* loc 2: 0=plain, 4=AA line, 6=menu hex glass */
} Gpu2DVert;

/* ================= Native 2D Sorted Command Stream ================= */

enum {
    GPU2D_TRIS   = 0,
    GPU2D_SPRITE = 1,
    GPU2D_TEXT   = 2
};

typedef struct Gpu2DCmd {
    int32_t  z_order;
    uint32_t seq;
    uint8_t  kind;
    union {
        struct {
            uint32_t first_vert;
            uint32_t num_verts;
        } tris;
        struct {
            int32_t  cmd_x, cmd_y;
            int32_t  crop_fp;
            uint16_t tint_val;
            uint8_t  alpha_lv;
            uint8_t  flags;
            int32_t  req_frm;
            uint32_t spr_addr;
            float    subpx_x, subpx_y;
        } sprite;
        struct {
            int32_t  box_x, box_w, box_y, box_h, scroll;
            int8_t   style, align;
            uint16_t color4k;
            uint32_t char_off;
            uint16_t len;
        } text;
    } u;
} Gpu2DCmd;

/* ================= Accumulated Frame Scene ================= */

typedef struct Gpu3DScene {
    /* Dynamic per-frame 3D opaque mesh buckets indexed by iWindingMode (0=no-cull, 1=CCW, 2=CW) */
    Gpu3DVert     *mesh3d[3];
    uint32_t       mesh3d_cnt[3];
    uint32_t       mesh3d_cap[3];

    /* Dynamic per-frame 3D AA neon lines (4 verts per line, drawn via static quad EBO) */
    Gpu3DLineVert *lines3d;
    uint32_t       lines3d_cnt;
    uint32_t       lines3d_cap;

    /* Dynamic per-frame 3D plasma orb points (4 verts per point, drawn via static quad EBO) */
    Gpu3DPointVert *points3d;
    uint32_t        points3d_cnt;
    uint32_t        points3d_cap;

    /* Persistent VRAM-cached arena geometry (rebuilt only on authoritative ticks / state changes!) */
    bool           arena_active;
    uint64_t       arena_version;
    uint64_t       arena_tick_gen;
    float          arena_shift_x;
    float          arena_shift_z;
    Gpu3DVert     *arena_mesh[3];
    uint32_t       arena_mesh_cnt[3];
    uint32_t       arena_mesh_cap[3];
    Gpu3DLineVert *arena_lines;
    uint32_t       arena_lines_cnt;
    uint32_t       arena_lines_cap;

    /* Toroidal 3x3 GPU instancing ranges covering dynamic uncollected pickups */
    bool           has_torus_wrap;
    float          torus_span_x;
    float          torus_span_z;
    uint32_t       torus_mesh_start[3];
    uint32_t       torus_mesh_end[3];
    uint32_t       torus_line_start;
    uint32_t       torus_line_end;

    /* 2D UI / HUD / Menu geometry & sorted command streams */
    Gpu2DVert     *verts2d;
    uint32_t       verts2d_cnt;
    uint32_t       verts2d_cap;

    uint16_t      *text_pool;
    uint32_t       text_pool_cnt;
    uint32_t       text_pool_cap;

    Gpu2DCmd      *bg_cmds;
    uint32_t       bg_cmds_cnt;
    uint32_t       bg_cmds_cap;

    Gpu2DCmd      *fg_cmds;
    uint32_t       fg_cmds_cnt;
    uint32_t       fg_cmds_cap;

    uint32_t       next_seq;

    /* Camera / lighting / depth snapshot from CRenderer3D */
    bool           has_3d;
    float          view_proj_row[4][4];
    float          vp_sx, vp_sy, vp_tx, vp_ty;
    float          light_x, light_y, light_z, light_intensity;
    float          near_z, far_z;
    float          fog_range, fog_scale;
} Gpu3DScene;

extern Gpu3DScene g_gpu3d;

/* ================= Frame & Geometry Submission API ================= */

void gpu3d_shutdown(void);
void gpu3d_mark_arena_tick(void);
void gpu3d_begin_frame(const CRenderer3D *r);
void gpu3d_end_frame(const CRenderer3D *r);

void gpu3d_transform_vertices(const CRenderer3D *r, const TVector4 *src, int32_t count);
void gpu3d_end_vertices(void);

void gpu3d_draw_primitives(const CRenderer3D *r, int32_t mode, const TVector4 *verts,
                           int32_t nverts, const TRendMaterial *mat);
void gpu3d_draw_indexed(const CRenderer3D *r, int32_t mode, const TVector4 *verts,
                        int32_t nverts, const uint32_t *indices, int32_t nindices,
                        const TRendMaterial *mat, bool hex_double_inc_quirk);

void gpu3d_submit_text(const CRenderer3D *r, int32_t x, int32_t y,
                       const uint16_t *chars, int32_t len, int32_t color,
                       int32_t box_w, int32_t box_h, int32_t font_id,
                       int32_t align, int32_t scroll);

void gpu3d_submit_sprite(const CRenderer3D *r, int32_t x, int32_t y, uint32_t spr_addr,
                         bool has_crop, TFixed crop_fp, int32_t tint,
                         int32_t frame, int32_t alpha);

/* Single-pass native float32 arena emitter with persistent GPU VBO cache */
void gpu3d_torus_begin(float span_x, float span_z);
void gpu3d_torus_end(void);
void gpu3d_emit_arena(const CArena *a, const CRenderer3D *r, bool torus_wrap,
                      uint32_t *out_vis_pickups, int32_t *out_num_vis_pickups);

#endif /* SNAKES_GL_GPU3D_H */
