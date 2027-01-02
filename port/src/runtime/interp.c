/*
 * True 3D World-Space Scene Interpolator for High-FPS (60 / 120 / 144 / 240+ Hz)
 *
 * The Snakes simulation runs at a fixed 21.333 Hz (46,875 us = 3/64 s).
 * At the end of each authoritative tick, we snapshot the 3D world-space poses
 * of the camera, curved/morphing arena, snakes (+ attachments & explosions),
 * pickups, BIX enemies, world animations, sliding UI widgets, HUD bars/banners,
 * scrolling menu background, and post-process fades.
 *
 * Between ticks, at any VSync display time alpha in [0, 1], interp_render_frame()
 * temporarily writes the smoothly interpolated 3D poses into guest state, re-runs
 * the real decompiled 3D engine (CgameEngine::DrawFrame + OpenGL display-list pass)
 * with draw-time state mutations guarded, and immediately restores the exact
 * authoritative post-tick state so simulation parity is 100% untouched.
 */
#include "interp.h"
#include "mem.h"
#include "hle.h"
#include "hooks.h"
#include "../renderer/gl_renderer.h"
#include "../renderer/gl_gpu3d.h"
#include "../game/math3d.h"
#include "../game/camera3d.h"
#include "../game/arena.h"
#include "../game/entities.h"
#include "../game/bix_hud.h"
#include "../game/engine.h"
#include "../game/ui.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

extern void recomp_call(Cpu *cpu, uint32_t addr);
extern void arena_rebuild_curve_matrices_readonly(CArena *a);
extern void menu_item_build_all_verts_fp(uint32_t item, int32_t y_fp, int32_t h_fp);

/* ================= Public Globals ================= */
bool     g_interp_subframe    = false;
float    g_interp_alpha       = 1.0f;
uint32_t g_gl_bg_spr_a        = 0u;
uint32_t g_gl_bg_spr_b        = 0u;
float    g_gl_sprite_subpx_x  = 0.0f;
float    g_gl_sprite_subpx_y  = 0.0f;

/* ================= Snapshot Limits ================= */
#define MAX_SNAKES         4
#define MAX_SNAKE_RINGS    32
#define MAX_SNAP_PICKUPS   512
#define MAX_SNAP_BIX       32
#define MAX_SNAP_WANIMS    64
#define MAX_SNAP_MENU      64

/* ================= Snapshot Structs ================= */

typedef struct SnapExplosion {
    uint32_t va;
    bool     active;
    TVector4 spark_verts[96];
    TVector4 debris_pos[20];
    TFixed   scale;
    TFixed   spin;
} SnapExplosion;

typedef struct SnapSnake {
    uint32_t   va;
    uint8_t    active;
    uint8_t    visible;
    uint8_t    dying;
    uint8_t    dead;
    uint8_t    ghost_active;
    int32_t    length;

    TVector4   head_pos;
    TVector4   head_rot;
    TFixed     target_rot_y;     /* Clean logical heading yaw for smooth camera target */
    TVector4   head_world;       /* Projected onto curved arena surface */
    TVector4   cam_target_pos;
    TFixed     tilt_angle;
    TFixed     flash_phase;
    TFixed     saved_scale;
    TFixed     mult_flash_scale;
    uint8_t    mult_flash_active;

    int32_t    num_rings;
    TVector4   ring_pos[MAX_SNAKE_RINGS];
    TVector4   ring_rot[MAX_SNAKE_RINGS];
    TFixed     ring_scale[MAX_SNAKE_RINGS];

    /* Score popups (chain & total) */
    int32_t    chain_popup_vals[16];
    TFixed     chain_popup_scales[16];
    int32_t    total_popup_vals[16];
    TFixed     total_popup_scales[16];

    /* Attachments */
    uint32_t   orbit_va;
    uint8_t    orbit_active;
    int32_t    orbit_phase;
    TMatrix4x4 orbit_mat;
    TFixed     orbit_yaw;

    uint32_t   compass_va;
    TFixed     compass_spin;
    TFixed     compass_sweep;
    TMatrix4x4 compass_mat;
    TFixed     compass_yaw;

    /* Explosion FX */
    SnapExplosion exp;

    /* Visual-synced T0 target-tile hold (prevents premature next-tile highlight during T0 approach) */
    bool     hold_target_tile;
    uint8_t  player_idx;
    int32_t  held_target_side;
    TVector4 held_head_grid;
    TVector4 held_target_grid;
} SnapSnake;

typedef struct SnapPickup {
    uint32_t va;
    int32_t  slot;
    int32_t  type;
    uint8_t  dead;
    uint8_t  collected;
    TVector4 grid_pos;
    TVector4 world_pos;
    TVector4 rot;
    TFixed   spawn_scale;
    TFixed   shard_spin;
    TVector4 shard_offset[24];
} SnapPickup;

typedef struct SnapBix {
    uint32_t   va;
    int32_t    slot;
    uint32_t   vtable;
    uint8_t    alive;
    TVector4   grid_pos;
    TVector4   world_pos;
    TFixed     angle;
    TMatrix4x4 world_mat;
} SnapBix;

typedef struct SnapWorldAnim {
    uint32_t   va;
    uint8_t    active;
    TMatrix4x4 world_mat;
} SnapWorldAnim;

typedef struct SnapMenuItem {
    uint32_t va;
    uint8_t  animating;
    int32_t  y_int;
    int32_t  h_int;
    int32_t  orig_h;
    TFixed   scale;
    TFixed   y_fp;
    TFixed   fade;
    TFixed   pulse;
    TVector4 verts[12];
} SnapMenuItem;

typedef struct SnapCamera {
    TMatrix4x4 view_proj_mat;
    TMatrix4x4 viewport_mat;
    TMatrix4x4 proj_mat;
    TMatrix4x4 view_mat;
    TFixed     pos_x, pos_y, pos_z, pos_w;
    TFixed     follow_dist_z;
    TFixed     rot_x, rot_y, rot_z;
    TFixed     focal_dist;
    TFixed     tilt_x, tilt_y, tilt_z;
    TFixed     offset_x, offset_y, offset_z;
    TFixed     shake_rot_x, shake_rot_y, shake_rot_z;
    TFixed     shake_x;
    uint8_t    clear_white;
    bool       locked_to_view_snake;
} SnapCamera;

typedef struct SnapHudBanners {
    uint8_t  s0_active;
    uint32_t s0_phase;
    TFixed   s0_scale;
    TFixed   s0_fade;

    uint8_t  s1_active;
    uint32_t s1_phase;
    TFixed   s1_scale;
    TFixed   s1_fade;

    uint8_t  s3_active;
    uint32_t s3_phase;
    TFixed   s3_val;

    uint32_t boost_bar_va;
    TFixed   boost_cur;
    uint32_t health_bar_va;
    TFixed   health_cur;
} SnapHudBanners;

typedef struct SceneSnapshot {
    bool           valid;
    uint64_t       arena_gen;
    uint32_t       eng_va;
    uint32_t       rend_va;
    uint32_t       arena_va;
    uint32_t       state;
    uint32_t       sub_state;
    uint32_t       view_snake_idx;
    uint32_t       cam_mode;
    uint32_t       play_substate;

    /* Camera */
    SnapCamera     cam;

    /* Arena */
    bool           has_arena;
    uint8_t        arena_wireframe;
    int32_t        arena_shape;
    int32_t        arena_width;
    int32_t        arena_height;
    int32_t        arena_cur_side;
    TVector4       arena_center;
    TFixed         arena_morph_param;
    TFixed         arena_pulse_val;
    TMatrix4x4     arena_pulse_mat;
    uint32_t       arena_pulse_green;
    uint32_t       arena_pulse_red;

    /* Snakes */
    SnapSnake      snakes[MAX_SNAKES];

    /* Pickups */
    int32_t        num_pickups;
    SnapPickup     pickups[MAX_SNAP_PICKUPS];

    /* BIX enemies */
    int32_t        num_bix;
    SnapBix        bix[MAX_SNAP_BIX];

    /* World anims */
    int32_t        num_wanims;
    SnapWorldAnim  wanims[MAX_SNAP_WANIMS];

    /* UI Menu items (active + exiting pages) */
    int32_t        num_menu_items;
    SnapMenuItem   menu_items[MAX_SNAP_MENU];

    /* Menu background scroll */
    uint8_t        menu_bg_enabled;
    int32_t        menu_bg_x;
    int32_t        menu_bg_y;
    uint32_t       menu_bg_flip;

    /* HUD banners & bars */
    SnapHudBanners hud;

    /* Post-fade & Clear Mode 4 BG pulse */
    InterpRenderFx fx;
} SceneSnapshot;

/* ================= Static State ================= */
static SceneSnapshot s_snaps[2];
static int           s_curr_idx = 0;
static bool          s_has_prev = false;
static uint64_t      s_arena_generation = 0;

static InterpRenderFx s_last_authoritative_fx;
static InterpRenderFx s_subframe_fx;

/* Interpolated snake poses active during g_interp_subframe == true */
typedef struct InterpSnakeCache {
    uint32_t va;
    bool     valid;
    TVector4 head_pos;
    TVector4 head_rot;
    TVector4 cam_target_pos;
    int32_t  num_rings;
    TVector4 ring_pos[MAX_SNAKE_RINGS];
    TVector4 ring_rot[MAX_SNAKE_RINGS];
    TFixed   ring_scale[MAX_SNAKE_RINGS];
    uint32_t orbit_va;
    bool     orbit_valid;
    float    orbit_phase;
    bool     hold_target_tile;
    uint8_t  player_idx;
    int32_t  held_target_side;
    TVector4 held_head_grid;
    TVector4 held_target_grid;
} InterpSnakeCache;

static InterpSnakeCache s_snake_cache[MAX_SNAKES];

/* Interpolated menu BG scroll active during g_interp_subframe == true */
static bool     s_menu_bg_valid = false;
static int32_t  s_menu_bg_ix    = 0;
static int32_t  s_menu_bg_iy    = 0;
static float    s_menu_bg_fx    = 0.0f;
static float    s_menu_bg_fy    = 0.0f;
static uint32_t s_menu_bg_flip  = 0;

/* Phase-locked tick clock */
static uint64_t s_pending_tick_us   = 0;
static uint64_t s_pending_period_us = 46875ull;
static uint64_t s_ideal_tick_us     = 0;
static uint64_t s_period_us         = 46875ull;
static bool     s_external_clock    = false;
static uint32_t s_timing_epoch      = 1u;

/* Backup of CArena::iCurveMatrices when modified during subframe */
static TMatrix4x4 s_saved_curve_mats[256];
static int32_t    s_saved_curve_count = 0;

/* Pending corner-grace rewind delta (consumed on next render to smoothly decay only real rewinds) */
static uint32_t s_pending_rewind_va = 0;
static double   s_pending_rewind_dx = 0.0;
static double   s_pending_rewind_dy = 0.0;
static double   s_pending_rewind_dz = 0.0;

/* Continuous-time 60/120/144 Hz critically-damped visual camera state (gameplay HD mode) */
typedef struct VisCamState {
    bool     valid;
    uint32_t eng_va;
    uint32_t arena_va;
    uint32_t view_snake_idx;
    uint64_t last_us;

    double   rot_x, vel_rot_x;
    double   rot_y, vel_rot_y;
    double   rot_z, vel_rot_z;

    /* Zero-lag residual offset: strictly 0 during all normal straight/turn motion;
     * non-zero ONLY for ~80 ms after an explicit Corner Grace rewind to hide the jump. */
    double   rewind_off_x;
    double   rewind_off_y;
    double   rewind_off_z;
} VisCamState;

static VisCamState s_vis_cam;

/* ================= Math Helpers ================= */

static inline bool va_valid(uint32_t va, uint32_t sz) {
    return va >= GUEST_RAM_BASE && (uint64_t)(va - GUEST_RAM_BASE) + sz <= GUEST_RAM_SIZE;
}

static inline bool pickup_live_in_arena(const CArena *a, const SnapPickup *sp) {
    if (!a || sp->slot < 0 || sp->slot >= 512) return false;
    if (!va_valid(a->iPickups, 512u * 4u)) return false;
    if (GUEST_PTR(const uint32_t, a->iPickups)[sp->slot] != sp->va) return false;
    if (!va_valid(sp->va, sizeof(CPickup))) return false;
    return GUEST_PTR(const CPickup, sp->va)->vtable == VTABLE_CPICKUP;
}

static inline bool bix_live_in_arena(const CArena *a, const SnapBix *sb) {
    if (!a || sb->slot < 0 || sb->slot >= a->iNumDynamicObjs) return false;
    if (!va_valid(a->iDynamicObjs, (uint32_t)a->iNumDynamicObjs * 4u)) return false;
    if (GUEST_PTR(const uint32_t, a->iDynamicObjs)[sb->slot] != sb->va) return false;
    if (!va_valid(sb->va, sizeof(CBixBase))) return false;
    return GUEST_PTR(const CBixBase, sb->va)->vtable == sb->vtable;
}

static inline bool wanim_live_in_arena(const CArena *a, uint32_t wa_va) {
    if (!a || !va_valid(a->iWorldAnims, 64u * (uint32_t)sizeof(CWorldAnimEffect))) return false;
    if (wa_va < a->iWorldAnims) return false;
    uint32_t rel = wa_va - a->iWorldAnims;
    return rel < 64u * (uint32_t)sizeof(CWorldAnimEffect) &&
           (rel % (uint32_t)sizeof(CWorldAnimEffect)) == 0u;
}

static inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline double clampd(double v, double lo, double hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline double wrap_angle_4096(double a) {
    a = fmod(a + 2048.0, 4096.0);
    if (a < 0.0) a += 4096.0;
    return a - 2048.0;
}

/* Exact analytical critically-damped 2nd-order spring on cyclic 4096-turn angles (C1 smooth, zero overshoot) */
static inline void smooth_damp_angle(double *cur, double *vel, double target, double tau, double dt) {
    if (dt <= 0.0) return;
    if (tau <= 1e-4) {
        *cur = wrap_angle_4096(target);
        *vel = 0.0;
        return;
    }
    double w  = 2.0 / tau;
    double e0 = wrap_angle_4096(*cur - target);
    double v0 = *vel;
    double ex = exp(-w * dt);
    double c2 = v0 + w * e0;
    double e1 = (e0 + c2 * dt) * ex;
    double v1 = (v0 - w * c2 * dt) * ex;
    *cur = wrap_angle_4096(target + e1);
    *vel = v1;
}

static inline float lerpf(float a, float b, float t) {
    return a + (b - a) * t;
}

static inline TFixed lerp_fx(TFixed a, TFixed b, float t) {
    return a + (TFixed)llround((double)(b - a) * (double)t);
}

static inline TFixed lerp_angle_fx(TFixed a, TFixed b, float t) {
    TFixed d = math_angle_diff(a, b);
    return a + (TFixed)llround((double)d * (double)t);
}

static inline TVector4 lerp_vec3(const TVector4 *a, const TVector4 *b, float t) {
    TVector4 o;
    o.x = lerp_fx(a->x, b->x, t);
    o.y = lerp_fx(a->y, b->y, t);
    o.z = lerp_fx(a->z, b->z, t);
    o.w = FX_ONE;
    return o;
}

/* Toroidal-aware coordinate lerp with teleport snap (> 4 tiles) */
static inline TFixed lerp_coord_wrapped(TFixed a, TFixed b, float t, TFixed period_fp, bool can_wrap) {
    TFixed d = b - a;
    if (can_wrap && period_fp > 0) {
        TFixed half = period_fp >> 1;
        if (d > half) {
            d -= period_fp;
        } else if (d < -half) {
            d += period_fp;
        }
    }
    /* Snap across teleports or discontinuous resets (> 4 grid units) */
    if (d > 0x4000 || d < -0x4000) return b;

    TFixed res = a + (TFixed)llround((double)d * (double)t);
    if (can_wrap && period_fp > 0) {
        while (res < 0) res += period_fp;
        while (res >= period_fp) res -= period_fp;
    }
    return res;
}

static inline TVector4 lerp_grid_world_pos(const TVector4 *a, const TVector4 *b, float t,
                                           TFixed w_fp, TFixed h_fp, bool wrap_x, bool wrap_z) {
    /* Snap if Y jumped dramatically (e.g. instant teleport across sides without flip) */
    TFixed dy = b->y - a->y;
    if (dy > 0x4000 || dy < -0x4000) return *b;

    TFixed x = lerp_coord_wrapped(a->x, b->x, t, w_fp, wrap_x);
    TFixed z = lerp_coord_wrapped(a->z, b->z, t, h_fp, wrap_z);
    /* If either X or Z snapped due to teleport, snap the whole vector */
    TFixed dx = b->x - a->x;
    if (wrap_x && w_fp > 0) {
        if (dx > (w_fp >> 1)) dx -= w_fp;
        else if (dx < -(w_fp >> 1)) dx += w_fp;
    }
    TFixed dz = b->z - a->z;
    if (wrap_z && h_fp > 0) {
        if (dz > (h_fp >> 1)) dz -= h_fp;
        else if (dz < -(h_fp >> 1)) dz += h_fp;
    }
    if (dx > 0x4000 || dx < -0x4000 || dz > 0x4000 || dz < -0x4000) return *b;

    TVector4 o;
    o.x = x;
    o.y = lerp_fx(a->y, b->y, t);
    o.z = z;
    o.w = FX_ONE;
    return o;
}

static inline void mat4_set_id(TMatrix4x4 *m) {
    memset(m, 0, sizeof(*m));
    m->m[0][0] = FX_ONE;
    m->m[1][1] = FX_ONE;
    m->m[2][2] = FX_ONE;
    m->m[3][3] = FX_ONE;
}

static inline bool shape_wraps_x(int32_t shape) {
    return shape == 2 || shape == 4 || shape == 7 || shape == 9;
}

static inline bool shape_wraps_z(int32_t shape) {
    return shape == 2 || shape == 9;
}

/* Exact projection of snake head onto curved arena surface (mirrors CSnake::GetHeadWorldPos) */
static void eval_snake_head_world(CArena *a, uint32_t arena_va,
                                  const TVector4 *pos, const TVector4 *rot, TFixed tilt,
                                  TVector4 *out) {
    TMatrix4x4 m_acc, m_rotx, m_roty, m_tmp1, m_tmp2;
    mat4_set_id(&m_acc);
    mat4_set_id(&m_rotx);
    mat4_set_id(&m_roty);

    TFixed yaw = rot->y + tilt;
    mat4_set_rotate_x(&m_rotx, -rot->x);
    mat4_set_rotate_y(&m_roty, -yaw);

    mat4_mul(&m_tmp1, &m_acc, &m_rotx);
    mat4_mul(&m_tmp2, &m_tmp1, &m_roty);
    m_acc = m_tmp2;

    m_acc.m[0][3] = 0;
    m_acc.m[1][3] = pos->y;
    arena_set_curve_matrix_z(a, &m_acc, pos->z);

    const TMatrix4x4 *curveX = GUEST_PTR(const TMatrix4x4,
                                         arena_get_curve_matrix_x(a, arena_va, pos->x));
    mat4_mul(&m_tmp1, &m_acc, curveX);
    m_acc = m_tmp1;

    TVector4 origin = { 0, 0, 0, FX_ONE };
    mat4_mul_vec4(&m_acc, out, &origin);
}

/* Exact rebuild of CSnakeAttachBase::iWorldMatrix from interpolated head pose */
static void rebuild_attach_matrix(CSnakeAttachBase *b, CArena *a, uint32_t arena_va,
                                  const TVector4 *cam_target_pos, const TVector4 *head_rot) {
    TMatrix4x4 m_scale, m_roty, m_rotx, m_tmp, m_trans, m_prod;
    memset(&m_scale, 0, sizeof(m_scale));
    mat4_set_scale(&m_scale, 0x1400);
    memset(&m_roty, 0, sizeof(m_roty));
    memset(&m_rotx, 0, sizeof(m_rotx));
    mat4_set_id(&m_tmp);
    mat4_set_id(&m_trans);

    mat4_set_rotate_y(&m_roty, -head_rot->y);
    mat4_set_rotate_x(&m_rotx, -head_rot->x);
    mat4_mul(&m_prod, &m_rotx, &m_roty);
    m_tmp = m_prod;
    mat4_mul(&m_prod, &m_scale, &m_tmp);
    m_tmp = m_prod;

    const TMatrix4x4 *curveX = GUEST_PTR(const TMatrix4x4,
                                         arena_get_curve_matrix_x(a, arena_va, cam_target_pos->x));
    mat4_mul(&m_prod, &m_tmp, curveX);
    TMatrix4x4 m_step = m_prod;

    arena_set_curve_matrix_z(a, &m_trans, cam_target_pos->z);
    m_trans.m[1][3] = cam_target_pos->y >> 1;
    mat4_mul(&m_prod, &m_step, &m_trans);
    b->iWorldMatrix = m_prod;
    b->iHeadYaw = head_rot->y;
}

/* Exact projection of CPickup::iWorldPos onto curved arena surface */
static void project_pickup_world_pos(CArena *a, uint32_t arena_va, CPickup *p) {
    TVector4 pos = { 0, 0, 0, FX_ONE };
    arena_grid_to_world(a, &pos, &p->iGridPos);

    TMatrix4x4 m;
    mat4_set_id(&m);
    m.m[0][3] = 0;
    m.m[1][3] = pos.y;
    arena_set_curve_matrix_z(a, &m, pos.z);

    const TMatrix4x4 *curveX = GUEST_PTR(const TMatrix4x4,
                                         arena_get_curve_matrix_x(a, arena_va, pos.x));
    TMatrix4x4 combined;
    mat4_mul(&combined, &m, curveX);
    TVector4 origin = { 0, 0, 0, FX_ONE };
    mat4_mul_vec4(&combined, &p->iWorldPos, &origin);
}

/* Exact rebuild of CBixBase::iWorldMatrix */
static void rebuild_bix_matrix(CBixBase *b, CArena *a, uint32_t arena_va) {
    TMatrix4x4 rot;
    TFixed yaw = (b->vtable == VTABLE_CBIXBLOCKER) ? (-b->iAngle - 0x800) : (-b->iAngle);
    mat4_set_rotate_y(&rot, yaw);
    if (b->iGridPos.y <= 0) {
        TMatrix4x4 rx, tmp;
        mat4_set_rotate_x(&rx, 0x800);
        mat4_mul(&tmp, &rx, &rot);
        rot = tmp;
    }
    uint32_t mx_va = arena_get_curve_matrix_x(a, arena_va, b->iWorldPos.x);
    b->iWorldMatrix = *GUEST_PTR(const TMatrix4x4, mx_va);
    arena_set_curve_matrix_z(a, &b->iWorldMatrix, b->iWorldPos.z);
    TMatrix4x4 res;
    mat4_mul(&res, &rot, &b->iWorldMatrix);
    b->iWorldMatrix = res;
}

/* ================= Snapshot Capture ================= */

static void capture_menu_page_items(SceneSnapshot *snap, uint32_t page_va) {
    if (!va_valid(page_va, 0x138u)) return;

    /* Helper lambda-style capture for an item VA */
    uint32_t to_cap[MAX_SNAP_MENU];
    int n_cap = 0;
    to_cap[n_cap++] = page_va;

    uint32_t arr = mem_r32(page_va + 0x130u);
    if (va_valid(arr, 4u)) {
        for (int i = 0; i < MAX_SNAP_MENU - 1 && n_cap < MAX_SNAP_MENU; i++) {
            uint32_t it = mem_r32(arr + (uint32_t)i * 4u);
            if (!it) break;
            if (!va_valid(it, 0x12Cu)) break;
            to_cap[n_cap++] = it;
        }
    }

    for (int i = 0; i < n_cap && snap->num_menu_items < MAX_SNAP_MENU; i++) {
        uint32_t it = to_cap[i];
        /* Avoid duplicates if exiting == top */
        bool dup = false;
        for (int j = 0; j < snap->num_menu_items; j++) {
            if (snap->menu_items[j].va == it) { dup = true; break; }
        }
        if (dup) continue;

        SnapMenuItem *m = &snap->menu_items[snap->num_menu_items++];
        m->va        = it;
        m->animating = mem_r8(it + 0x120u);
        m->y_int     = (int32_t)mem_r32(it + 0x08u);
        m->h_int     = (int32_t)mem_r32(it + 0x14u);
        m->orig_h    = (int32_t)mem_r32(it + 0xF4u);
        m->scale     = (TFixed)mem_r32(it + 0xF8u);
        m->y_fp      = (TFixed)mem_r32(it + 0x104u);
        m->fade      = (TFixed)mem_r32(it + 0x118u);
        m->pulse     = (TFixed)mem_r32(it + 0x11Cu);
        memcpy(m->verts, mem_ptr(it + 0x24u), sizeof(m->verts));
    }
}

static void capture_scene(SceneSnapshot *snap, uint32_t eng_va) {
    memset(snap, 0, sizeof(*snap));
    if (!va_valid(eng_va, 0x18B30u)) return;

    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    if (!va_valid(rend_va, sizeof(CRenderer3D))) return;

    snap->valid          = true;
    snap->arena_gen      = s_arena_generation;
    snap->eng_va         = eng_va;
    snap->rend_va        = rend_va;
    snap->state          = mem_r32(eng_va + ENG_OFF_STATE);
    snap->sub_state      = mem_r32(eng_va + 0x18E8u);
    snap->view_snake_idx = mem_r32(eng_va + 0x17A8u);
    if (snap->view_snake_idx >= MAX_SNAKES) snap->view_snake_idx = 0;
    snap->cam_mode       = mem_r32(eng_va + ENG_OFF_PAUSE_STATE);
    snap->play_substate  = mem_r32(eng_va + ENG_OFF_PLAY_SUBSTATE);

    /* 1. Camera / CRenderer3D */
    const CRenderer3D *r = GUEST_PTR(const CRenderer3D, rend_va);
    snap->cam.view_proj_mat = r->iViewProjMatrix;
    snap->cam.viewport_mat  = r->iViewportMatrix;
    snap->cam.proj_mat      = r->iProjMatrix;
    snap->cam.view_mat      = r->iViewMatrix;
    snap->cam.pos_x         = r->iCamPosX;
    snap->cam.pos_y         = r->iCamPosY;
    snap->cam.pos_z         = r->iCamPosZ;
    snap->cam.pos_w         = r->iCamPosW;
    snap->cam.follow_dist_z = r->iCamFollowDistZ;
    snap->cam.rot_x         = r->iCamRotX;
    snap->cam.rot_y         = r->iCamRotY;
    snap->cam.rot_z         = r->iCamRotZ;
    snap->cam.focal_dist    = r->iFocalDist;
    snap->cam.tilt_x        = r->iCamTiltX;
    snap->cam.tilt_y        = r->iCamTiltY;
    snap->cam.tilt_z        = r->iCamTiltZ;
    snap->cam.offset_x      = r->iCamOffsetX;
    snap->cam.offset_y      = r->iCamOffsetY;
    snap->cam.offset_z      = r->iCamOffsetZ;
    snap->cam.shake_rot_x   = r->iCamShakeRotX;
    snap->cam.shake_rot_y   = r->iCamShakeRotY;
    snap->cam.shake_rot_z   = r->iCamShakeRotZ;
    snap->cam.shake_x       = r->iCamShakeX;
    snap->cam.clear_white   = r->iClearWhite;

    /* 2. Arena */
    uint32_t arena_va = mem_r32(eng_va + ENG_OFF_ARENA);
    snap->arena_va = arena_va;
    CArena *a = NULL;
    if (va_valid(arena_va, sizeof(CArena)) && mem_r32(arena_va) == VTABLE_CARENA) {
        a = GUEST_PTR(CArena, arena_va);
        snap->has_arena         = true;
        snap->arena_wireframe   = a->iWireframe;
        snap->arena_shape       = a->iArenaShape;
        snap->arena_width       = a->iWidth;
        snap->arena_height      = a->iHeight;
        snap->arena_cur_side    = a->iCurrentSide;
        snap->arena_center      = a->iCenterPos;
        snap->arena_morph_param = a->iMorphParam;
        snap->arena_pulse_val   = a->iPulseVal;
        snap->arena_pulse_mat   = a->iPulseScaleMat;
        snap->arena_pulse_green = a->iPulseGreen;
        snap->arena_pulse_red   = a->iPulseRed;
    }

    /* 3. Snakes (up to 4) */
    for (int i = 0; i < MAX_SNAKES; i++) {
        uint32_t s_va = mem_r32(eng_va + ENG_OFF_SNAKES + (uint32_t)i * 4u);
        SnapSnake *ss = &snap->snakes[i];
        ss->va = s_va;
        if (!va_valid(s_va, sizeof(CSnake))) continue;

        const CSnake *s = GUEST_PTR(const CSnake, s_va);
        ss->active            = s->iActive;
        ss->visible           = s->iVisible;
        ss->dying             = s->iDying;
        ss->dead              = s->iDead;
        ss->ghost_active      = s->iGhostActive;
        ss->length            = s->iLength;
        ss->cam_target_pos    = s->iCamTargetPos;
        ss->tilt_angle        = s->iTiltAngle;
        ss->flash_phase       = s->iFlashPhase;
        ss->saved_scale       = s->iSavedScale;
        ss->mult_flash_active = s->iMultFlashActive;
        ss->mult_flash_scale  = s->iMultFlashScale;

        /* Evaluate head pose at s->iSubFrac */
        ss->head_pos.x = fx_mul(s->iDeltaNode.iWorldPos.x, s->iSubFrac) + s->iHeadNode.iWorldPos.x;
        ss->head_pos.y = fx_mul(s->iDeltaNode.iWorldPos.y, s->iSubFrac) + s->iHeadNode.iWorldPos.y;
        ss->head_pos.z = fx_mul(s->iDeltaNode.iWorldPos.z, s->iSubFrac) + s->iHeadNode.iWorldPos.z;
        ss->head_pos.w = FX_ONE;

        ss->head_rot.x = fx_mul(s->iDeltaNode.iRot.x, s->iSubFrac) + s->iHeadNode.iRot.x;
        ss->head_rot.y = fx_mul(s->iDeltaNode.iRot.y, s->iSubFrac) + s->iHeadNode.iRot.y;
        ss->head_rot.z = fx_mul(s->iDeltaNode.iRot.z, s->iSubFrac) + s->iHeadNode.iRot.z;
        ss->head_rot.w = FX_ONE;
        ss->target_rot_y = s->iTargetNode.iRot.y;
        ss->player_idx   = s->iPlayerIdx;

        if (snake_is_t0_pivot_armed(s) && va_valid(s->iRingBuf, sizeof(TSnakeNode) * 64u)) {
            const TSnakeNode *ring = GUEST_PTR(const TSnakeNode, s->iRingBuf);
            bool body_on_target = false;
            for (int32_t seg = 0; seg < s->iLength; seg++) {
                int32_t idx = (s->iRingHead - seg) & 0x3F;
                if (ring[idx].iGridPos.x == s->iTargetNode.iGridPos.x &&
                    ring[idx].iGridPos.y == s->iTargetNode.iGridPos.y &&
                    ring[idx].iGridPos.z == s->iTargetNode.iGridPos.z) {
                    body_on_target = true;
                    break;
                }
            }
            if (!body_on_target) {
                ss->hold_target_tile = true;
                ss->held_head_grid   = s->iHeadNode.iGridPos;
                ss->held_target_grid = s->iTargetNode.iGridPos;
                ss->held_target_side = (s->iTargetNode.iGridPos.y > 0) ? 1 : 0;
            }
        }

        if (a && s->iArena == arena_va && a->iCurveMatrices != 0) {
            eval_snake_head_world(a, arena_va, &ss->head_pos, &ss->head_rot, s->iTiltAngle, &ss->head_world);
        }

        /* Evaluate drawn body rings (i = 2, 4, 6, ... < s->iLength - 1) */
        if (s->iActive && va_valid(s->iRingBuf, sizeof(TSnakeNode) * 64u) && s->iLength > 2) {
            const TSnakeNode *ring = GUEST_PTR(const TSnakeNode, s->iRingBuf);
            int32_t slot = 0;
            for (int32_t seg = 2; seg < s->iLength - 1 && slot < MAX_SNAKE_RINGS; seg += 2) {
                int32_t idx = (s->iRingHead - seg) & 0x3F;
                TVector4 p = ring[idx].iWorldPos;
                TVector4 rt = ring[idx].iRot;
                if (s->iGrowForever && seg == s->iLength - 2) {
                    p.x += ring[idx].iPosDelta.x;
                    p.y += ring[idx].iPosDelta.y;
                    p.z += ring[idx].iPosDelta.z;
                    rt.x += ring[idx].iRotDelta.x;
                    rt.y += ring[idx].iRotDelta.y;
                    rt.z += ring[idx].iRotDelta.z;
                } else {
                    p.x += fx_mul(ring[idx].iPosDelta.x, s->iSubFrac);
                    p.y += fx_mul(ring[idx].iPosDelta.y, s->iSubFrac);
                    p.z += fx_mul(ring[idx].iPosDelta.z, s->iSubFrac);
                    rt.x += fx_mul(ring[idx].iRotDelta.x, s->iSubFrac);
                    rt.y += fx_mul(ring[idx].iRotDelta.y, s->iSubFrac);
                    rt.z += fx_mul(ring[idx].iRotDelta.z, s->iSubFrac);
                }
                ss->ring_pos[slot] = p;
                ss->ring_rot[slot] = rt;
                /* Smoothly blend food-bulge scale across ring[idx] and ring[idx+1] using iSubFrac
                 * so food lumps glide down the snake body instead of blinking on alternating ring steps. */
                int32_t idx_next = (idx + 1) & 0x3F;
                TFixed sc0 = (ring[idx].iFlags & 0x400u) ? 0x666 : 0x400;
                TFixed sc1 = (ring[idx_next].iFlags & 0x400u) ? 0x666 : 0x400;
                ss->ring_scale[slot] = sc0 + fx_mul(sc1 - sc0, s->iSubFrac);
                slot++;
            }
            ss->num_rings = slot;
        }

        /* Score popups */
        memcpy(ss->chain_popup_vals,   s->iChainScore.iPopupVals,   sizeof(ss->chain_popup_vals));
        memcpy(ss->chain_popup_scales, s->iChainScore.iPopupScales, sizeof(ss->chain_popup_scales));
        memcpy(ss->total_popup_vals,   s->iTotalScore.iPopupVals,   sizeof(ss->total_popup_vals));
        memcpy(ss->total_popup_scales, s->iTotalScore.iPopupScales, sizeof(ss->total_popup_scales));

        /* OrbitFX */
        if (va_valid(s->iOrbitFX, sizeof(CSnakeOrbitFX))) {
            const CSnakeOrbitFX *fx = GUEST_PTR(const CSnakeOrbitFX, s->iOrbitFX);
            ss->orbit_va     = s->iOrbitFX;
            ss->orbit_active = fx->base.iActive;
            ss->orbit_phase  = fx->iOrbitPhase;
            ss->orbit_mat    = fx->base.iWorldMatrix;
            ss->orbit_yaw    = fx->base.iHeadYaw;
        }

        /* Compass */
        if (va_valid(s->iCompass, sizeof(CSnakeCompass))) {
            const CSnakeCompass *c = GUEST_PTR(const CSnakeCompass, s->iCompass);
            ss->compass_va    = s->iCompass;
            ss->compass_spin  = c->iSpinAngle;
            ss->compass_sweep = c->iSweepAngle;
            ss->compass_mat   = c->base.iWorldMatrix;
            ss->compass_yaw   = c->base.iHeadYaw;
        }

        /* ExplosionFX */
        if (va_valid(s->iExplosionFX, 0xF88u) && mem_r8(s->iExplosionFX + 0xF70u) == 0) {
            ss->exp.va     = s->iExplosionFX;
            ss->exp.active = true;
            memcpy(ss->exp.spark_verts, mem_ptr(s->iExplosionFX + 0x004u), sizeof(ss->exp.spark_verts));
            memcpy(ss->exp.debris_pos,  mem_ptr(s->iExplosionFX + 0xCDCu), sizeof(ss->exp.debris_pos));
            ss->exp.scale  = (TFixed)mem_r32(s->iExplosionFX + 0xF74u);
            ss->exp.spin   = (TFixed)mem_r32(s->iExplosionFX + 0xF64u);
        }
    }

    /* Determine whether camera is currently head-locked to view_snake */
    {
        const SnapSnake *vs = &snap->snakes[snap->view_snake_idx];
        if (snap->has_arena && vs->va != 0 && vs->active && !vs->dying) {
            TFixed dx = snap->cam.pos_x + vs->head_world.x;
            TFixed dy = snap->cam.pos_y + vs->head_world.y;
            TFixed dz = snap->cam.pos_z + vs->head_world.z;
            if (dx < 0) dx = -dx;
            if (dy < 0) dy = -dy;
            if (dz < 0) dz = -dz;
            if (dx < 0x100 && dy < 0x100 && dz < 0x100) {
                snap->cam.locked_to_view_snake = true;
            }
        }
    }

    /* 4. Pickups, BIX enemies & WorldAnims */
    if (a) {
        if (va_valid(a->iPickups, 512u * 4u)) {
            const uint32_t *pickups = GUEST_PTR(const uint32_t, a->iPickups);
            for (int i = 0; i < 512 && snap->num_pickups < MAX_SNAP_PICKUPS; i++) {
                uint32_t p_va = pickups[i];
                if (!va_valid(p_va, sizeof(CPickup))) continue;
                const CPickup *p = GUEST_PTR(const CPickup, p_va);
                if (p->iDead) continue;

                SnapPickup *sp = &snap->pickups[snap->num_pickups++];
                sp->va          = p_va;
                sp->slot        = i;
                sp->type        = p->iType;
                sp->dead        = p->iDead;
                sp->collected   = p->iCollected;
                sp->grid_pos    = p->iGridPos;
                sp->world_pos   = p->iWorldPos;
                sp->rot         = p->iRot;
                sp->spawn_scale = p->iSpawnScale;
                sp->shard_spin  = p->iShardSpinAngle;
                if (p->iCollected) {
                    memcpy(sp->shard_offset, p->iShardOffset, sizeof(sp->shard_offset));
                }
            }
        }

        if (a->iNumDynamicObjs > 0 && va_valid(a->iDynamicObjs, (uint32_t)a->iNumDynamicObjs * 4u)) {
            const uint32_t *objs = GUEST_PTR(const uint32_t, a->iDynamicObjs);
            int n = a->iNumDynamicObjs;
            if (n > MAX_SNAP_BIX) n = MAX_SNAP_BIX;
            for (int i = 0; i < n; i++) {
                uint32_t b_va = objs[i];
                if (!va_valid(b_va, sizeof(CBixBase))) continue;
                const CBixBase *b = GUEST_PTR(const CBixBase, b_va);
                SnapBix *sb = &snap->bix[snap->num_bix++];
                sb->va        = b_va;
                sb->slot      = i;
                sb->vtable    = b->vtable;
                sb->alive     = b->iAlive;
                sb->grid_pos  = b->iGridPos;
                sb->world_pos = b->iWorldPos;
                sb->angle     = b->iAngle;
                sb->world_mat = b->iWorldMatrix;
            }
        }

        if (va_valid(a->iWorldAnims, 64u * sizeof(CWorldAnimEffect))) {
            for (int i = 0; i < 64 && snap->num_wanims < MAX_SNAP_WANIMS; i++) {
                uint32_t wa_va = a->iWorldAnims + (uint32_t)i * (uint32_t)sizeof(CWorldAnimEffect);
                const CWorldAnimEffect *wa = GUEST_PTR(const CWorldAnimEffect, wa_va);
                if (!wa->iActive) continue;
                SnapWorldAnim *sw = &snap->wanims[snap->num_wanims++];
                sw->va        = wa_va;
                sw->active    = wa->iActive;
                sw->world_mat = wa->iWorldMatrix;
            }
        }
    }

    /* 5. UI Menus (exiting page + active top page) */
    uint32_t ui_va = mem_r32(eng_va + ENG_OFF_MENU_MGR);
    if (va_valid(ui_va, 0x29Cu)) {
        uint32_t exiting = mem_r32(ui_va + 0x14u);
        if (exiting) capture_menu_page_items(snap, exiting);

        uint32_t stack = mem_r32(ui_va + 0x10u);
        if (va_valid(stack, 0x0Cu)) {
            uint32_t top_node = mem_r32(stack + 4u);
            if (va_valid(top_node, 0x14u)) {
                uint32_t top_page = mem_r32(top_node + 0x10u);
                if (top_page) capture_menu_page_items(snap, top_page);
            }
        }
    }

    /* 6. Scrolling menu background */
    snap->menu_bg_enabled = mem_r8(eng_va + 0x833Cu);
    snap->menu_bg_x       = (int32_t)mem_r32(eng_va + 0x8340u);
    snap->menu_bg_y       = (int32_t)mem_r32(eng_va + 0x8344u);
    snap->menu_bg_flip    = mem_r32(eng_va + 0x8348u);

    /* 7. HUD banners & sprite bars */
    snap->hud.s0_active = mem_r8(eng_va + 0x18AA4u);
    snap->hud.s0_phase  = mem_r32(eng_va + 0x18ABCu);
    snap->hud.s0_scale  = (TFixed)mem_r32(eng_va + 0x18AB0u);
    snap->hud.s0_fade   = (TFixed)mem_r32(eng_va + 0x18AB4u);

    snap->hud.s1_active = mem_r8(eng_va + 0x18AC4u);
    snap->hud.s1_phase  = mem_r32(eng_va + 0x18ADCu);
    snap->hud.s1_scale  = (TFixed)mem_r32(eng_va + 0x18AD0u);
    snap->hud.s1_fade   = (TFixed)mem_r32(eng_va + 0x18AD4u);

    snap->hud.s3_active = mem_r8(eng_va + 0x18B04u);
    snap->hud.s3_phase  = mem_r32(eng_va + 0x18B1Cu);
    snap->hud.s3_val    = (TFixed)mem_r32(eng_va + 0x18B10u);

    uint32_t bbar = mem_r32(eng_va + ENG_OFF_BOOST_BAR);
    if (va_valid(bbar, sizeof(CSpriteBar))) {
        snap->hud.boost_bar_va = bbar;
        snap->hud.boost_cur    = GUEST_PTR(const CSpriteBar, bbar)->iCurVal;
    }
    uint32_t hbar = mem_r32(eng_va + ENG_OFF_HEALTH_BAR);
    if (va_valid(hbar, sizeof(CSpriteBar))) {
        snap->hud.health_bar_va = hbar;
        snap->hud.health_cur    = GUEST_PTR(const CSpriteBar, hbar)->iCurVal;
    }

    /* 8. Authoritative render FX (fade & pulsing BG) */
    snap->fx = s_last_authoritative_fx;
}

/* ================= Apply Interpolated Scene & Restore ================= */

static bool snapshots_compatible(const SceneSnapshot *p, const SceneSnapshot *c) {
    if (!p->valid || !c->valid) return false;
    if (p->eng_va != c->eng_va || p->rend_va != c->rend_va) return false;
    if (p->state != c->state) return false;
    /* Do not interpolate across sub_state 0 -> N transitions in init-driven states
     * (e.g., Level Intro / Arena Preview / MP Start / Attract Demo), because sub_state 0
     * still holds the previous state's camera/projection before init runs on the next tick. */
    if ((c->state == 5u || c->state == 8u || c->state == 13u ||
         c->state == 14u || c->state == 16u || c->state == 19u) &&
        p->sub_state == 0u && c->sub_state != 0u) {
        return false;
    }
    if (p->arena_va != c->arena_va) return false;
    if (p->arena_gen != c->arena_gen) return false;
    if (p->view_snake_idx != c->view_snake_idx) return false;
    if (p->has_arena != c->has_arena) return false;
    if (p->has_arena && (p->arena_wireframe != c->arena_wireframe ||
                         p->arena_shape != c->arena_shape ||
                         p->arena_width != c->arena_width ||
                         p->arena_height != c->arena_height)) {
        return false;
    }
    return true;
}

static void apply_interpolated_scene(const SceneSnapshot *prev, const SceneSnapshot *curr,
                                     float alpha, uint64_t render_now_us) {
    bool use_prev = (prev != NULL && snapshots_compatible(prev, curr) &&
                     (render_now_us > 0 || alpha < 0.9999f));
    float t = use_prev ? clampf(alpha, 0.0f, 1.0f) : 1.0f;

    memset(s_snake_cache, 0, sizeof(s_snake_cache));
    s_saved_curve_count = 0;

    uint32_t eng_va  = curr->eng_va;
    uint32_t rend_va = curr->rend_va;
    CRenderer3D *r   = GUEST_PTR(CRenderer3D, rend_va);
    CArena *a        = (curr->has_arena && va_valid(curr->arena_va, sizeof(CArena)))
                       ? GUEST_PTR(CArena, curr->arena_va) : NULL;

    TFixed arena_w_fp = curr->has_arena ? (curr->arena_width  << 12) : 0;
    TFixed arena_h_fp = curr->has_arena ? (curr->arena_height << 12) : 0;
    if (curr->has_arena && a && a->iGridType == 3) {
        arena_h_fp = fx_mul(arena_h_fp, 0x0DDB);
    }
    bool   wrap_x     = curr->has_arena && shape_wraps_x(curr->arena_shape);
    bool   wrap_z     = curr->has_arena && shape_wraps_z(curr->arena_shape);

    /* ---- 1. Arena (center, morph curves, pulse) ---- */
    if (a && use_prev) {
        a->iCenterPos = lerp_grid_world_pos(&prev->arena_center, &curr->arena_center, t,
                                            arena_w_fp, arena_h_fp, wrap_x, wrap_z);

        bool need_curve_rebuild = false;
        if (prev->arena_morph_param != curr->arena_morph_param) {
            a->iMorphParam = lerp_fx(prev->arena_morph_param, curr->arena_morph_param, t);
            need_curve_rebuild = true;
        } else if (curr->arena_shape == 8 &&
                   (prev->arena_center.x != curr->arena_center.x ||
                    prev->arena_center.z != curr->arena_center.z)) {
            need_curve_rebuild = true;
        }

        if (need_curve_rebuild && a->iCurveMatrices != 0) {
            int32_t cnt = a->iWidth + 3;
            if (cnt > 0 && cnt <= 256 && va_valid(a->iCurveMatrices, (uint32_t)cnt * sizeof(TMatrix4x4))) {
                memcpy(s_saved_curve_mats, GUEST_PTR(const TMatrix4x4, a->iCurveMatrices),
                       (size_t)cnt * sizeof(TMatrix4x4));
                s_saved_curve_count = cnt;
                arena_rebuild_curve_matrices_readonly(a);
            }
        }

        if (prev->arena_pulse_val != curr->arena_pulse_val) {
            TFixed pv = lerp_fx(prev->arena_pulse_val, curr->arena_pulse_val, t);
            a->iPulseVal = pv;
            TFixed p_scaled = fx_mul(0xF000, pv);
            int32_t pn = (p_scaled < 0) ? (((p_scaled - 1) >> 12) + 1) : (p_scaled >> 12);
            if (pn < 0) pn = 0; else if (pn > 15) pn = 15;
            a->iPulseGreen = (uint32_t)(pn << 4);
            a->iPulseRed   = (uint32_t)(pn << 8);
            mat4_set_scale(&a->iPulseScaleMat, (pv + 0x800) >> 1);
        }
    }

    /* ---- 2. Snakes (evaluated poses, attachments, popups, explosions) ---- */
    for (int i = 0; i < MAX_SNAKES; i++) {
        const SnapSnake *cs = &curr->snakes[i];
        const SnapSnake *ps = (use_prev && prev->snakes[i].va == cs->va) ? &prev->snakes[i] : NULL;
        if (!cs->va || !va_valid(cs->va, sizeof(CSnake))) continue;

        CSnake *s = GUEST_PTR(CSnake, cs->va);
        InterpSnakeCache *sc = &s_snake_cache[i];
        sc->va = cs->va;

        bool can_lerp_snake = (ps != NULL && ps->active && cs->active &&
                               ps->dying == cs->dying && ps->dead == cs->dead);

        if (can_lerp_snake) {
            sc->valid = true;
            sc->hold_target_tile = cs->hold_target_tile;
            sc->player_idx       = cs->player_idx;
            sc->held_target_side = cs->held_target_side;
            sc->held_head_grid   = cs->held_head_grid;
            sc->held_target_grid = cs->held_target_grid;
            sc->head_pos = lerp_grid_world_pos(&ps->head_pos, &cs->head_pos, t,
                                               arena_w_fp, arena_h_fp, wrap_x, wrap_z);
            sc->head_rot.x = lerp_angle_fx(ps->head_rot.x, cs->head_rot.x, t);
            sc->head_rot.y = lerp_angle_fx(ps->head_rot.y, cs->head_rot.y, t);
            sc->head_rot.z = lerp_angle_fx(ps->head_rot.z, cs->head_rot.z, t);
            sc->head_rot.w = FX_ONE;
            sc->cam_target_pos = lerp_grid_world_pos(&ps->cam_target_pos, &cs->cam_target_pos, t,
                                                     arena_w_fp, arena_h_fp, wrap_x, wrap_z);

            sc->num_rings = cs->num_rings;
            for (int k = 0; k < cs->num_rings; k++) {
                if (k < ps->num_rings) {
                    sc->ring_pos[k] = lerp_grid_world_pos(&ps->ring_pos[k], &cs->ring_pos[k], t,
                                                          arena_w_fp, arena_h_fp, wrap_x, wrap_z);
                    sc->ring_rot[k].x = lerp_angle_fx(ps->ring_rot[k].x, cs->ring_rot[k].x, t);
                    sc->ring_rot[k].y = lerp_angle_fx(ps->ring_rot[k].y, cs->ring_rot[k].y, t);
                    sc->ring_rot[k].z = lerp_angle_fx(ps->ring_rot[k].z, cs->ring_rot[k].z, t);
                    sc->ring_rot[k].w = FX_ONE;
                    sc->ring_scale[k] = lerp_fx(ps->ring_scale[k], cs->ring_scale[k], t);
                } else if (ps->num_rings > 0) {
                    int prev_tail = ps->num_rings - 1;
                    sc->ring_pos[k] = lerp_grid_world_pos(&ps->ring_pos[prev_tail], &cs->ring_pos[k], t,
                                                          arena_w_fp, arena_h_fp, wrap_x, wrap_z);
                    sc->ring_rot[k].x = lerp_angle_fx(ps->ring_rot[prev_tail].x, cs->ring_rot[k].x, t);
                    sc->ring_rot[k].y = lerp_angle_fx(ps->ring_rot[prev_tail].y, cs->ring_rot[k].y, t);
                    sc->ring_rot[k].z = lerp_angle_fx(ps->ring_rot[prev_tail].z, cs->ring_rot[k].z, t);
                    sc->ring_rot[k].w = FX_ONE;
                    sc->ring_scale[k] = lerp_fx(ps->ring_scale[prev_tail], cs->ring_scale[k], t);
                } else {
                    sc->ring_pos[k]   = cs->ring_pos[k];
                    sc->ring_rot[k]   = cs->ring_rot[k];
                    sc->ring_scale[k] = cs->ring_scale[k];
                }
            }

            s->iTiltAngle  = lerp_angle_fx(ps->tilt_angle, cs->tilt_angle, t);
            s->iFlashPhase = lerp_fx(ps->flash_phase, cs->flash_phase, t);
            if (ps->ghost_active && cs->ghost_active) {
                s->iSavedScale = lerp_fx(ps->saved_scale, cs->saved_scale, t);
            }
            if (ps->mult_flash_active && cs->mult_flash_active &&
                cs->mult_flash_scale >= ps->mult_flash_scale) {
                s->iMultFlashScale = lerp_fx(ps->mult_flash_scale, cs->mult_flash_scale, t);
            }

            /* Score popup scales */
            for (int j = 0; j < 16; j++) {
                if (ps->chain_popup_vals[j] == cs->chain_popup_vals[j] &&
                    cs->chain_popup_scales[j] > 0 && ps->chain_popup_scales[j] > 0 &&
                    abs(cs->chain_popup_scales[j] - ps->chain_popup_scales[j]) < 0x8000) {
                    s->iChainScore.iPopupScales[j] = lerp_fx(ps->chain_popup_scales[j],
                                                             cs->chain_popup_scales[j], t);
                }
                if (ps->total_popup_vals[j] == cs->total_popup_vals[j] &&
                    cs->total_popup_scales[j] > 0 && ps->total_popup_scales[j] > 0 &&
                    abs(cs->total_popup_scales[j] - ps->total_popup_scales[j]) < 0x8000) {
                    s->iTotalScore.iPopupScales[j] = lerp_fx(ps->total_popup_scales[j],
                                                             cs->total_popup_scales[j], t);
                }
            }

            /* Attachments: rebuild world matrices locked to interpolated head! */
            if (a && cs->orbit_va && cs->orbit_active && va_valid(cs->orbit_va, sizeof(CSnakeOrbitFX))) {
                CSnakeOrbitFX *fx = GUEST_PTR(CSnakeOrbitFX, cs->orbit_va);
                rebuild_attach_matrix(&fx->base, a, curr->arena_va, &sc->cam_target_pos, &sc->head_rot);

                if (ps->orbit_va == cs->orbit_va && ps->orbit_active) {
                    int32_t dp = cs->orbit_phase - ps->orbit_phase;
                    if (dp < -30) dp += 60;
                    else if (dp > 30) dp -= 60;
                    float ph = (float)ps->orbit_phase + (float)dp * t;
                    while (ph < 0.0f) ph += 60.0f;
                    while (ph >= 60.0f) ph -= 60.0f;
                    sc->orbit_va    = cs->orbit_va;
                    sc->orbit_valid = true;
                    sc->orbit_phase = ph;
                }
            }

            if (a && cs->compass_va && va_valid(cs->compass_va, sizeof(CSnakeCompass))) {
                CSnakeCompass *c = GUEST_PTR(CSnakeCompass, cs->compass_va);
                rebuild_attach_matrix(&c->base, a, curr->arena_va, &sc->cam_target_pos, &sc->head_rot);
                if (ps->compass_va == cs->compass_va) {
                    c->iSpinAngle  = lerp_angle_fx(ps->compass_spin, cs->compass_spin, t);
                    c->iSweepAngle = lerp_fx(ps->compass_sweep, cs->compass_sweep, t);
                }
            }
        } else {
            sc->valid            = false;
            sc->hold_target_tile = false;
            sc->head_pos         = cs->head_pos;
            sc->head_rot         = cs->head_rot;
            sc->cam_target_pos   = cs->cam_target_pos;
        }

        /* ExplosionFX */
        if (use_prev && ps != NULL && ps->exp.active && cs->exp.active &&
            ps->exp.va == cs->exp.va && va_valid(cs->exp.va, 0xF88u)) {
            uint32_t eva = cs->exp.va;
            for (int k = 0; k < 96; k++) {
                TVector4 v = lerp_vec3(&ps->exp.spark_verts[k], &cs->exp.spark_verts[k], t);
                memcpy(mem_ptr(eva + 0x004u + (uint32_t)k * 16u), &v, 16);
            }
            for (int k = 0; k < 20; k++) {
                TVector4 v = lerp_vec3(&ps->exp.debris_pos[k], &cs->exp.debris_pos[k], t);
                memcpy(mem_ptr(eva + 0xCDCu + (uint32_t)k * 16u), &v, 16);
            }
            mem_w32(eva + 0xF74u, (uint32_t)lerp_fx(ps->exp.scale, cs->exp.scale, t));
            mem_w32(eva + 0xF64u, (uint32_t)(lerp_angle_fx(ps->exp.spin, cs->exp.spin, t) & 0xFFF));
        }
    }

    /* ---- 3. Camera (CRenderer3D) ---- */
    if (use_prev) {
        bool cam_cut = false;
        {
            int64_t dx = (int64_t)curr->cam.pos_x - (int64_t)prev->cam.pos_x;
            int64_t dy = (int64_t)curr->cam.pos_y - (int64_t)prev->cam.pos_y;
            int64_t dz = (int64_t)curr->cam.pos_z - (int64_t)prev->cam.pos_z;
            int64_t df = (int64_t)curr->cam.focal_dist - (int64_t)prev->cam.focal_dist;
            if (dx < 0) dx = -dx;
            if (dy < 0) dy = -dy;
            if (dz < 0) dz = -dz;
            if (df < 0) df = -df;
            if (dx > 0x20000 || dy > 0x20000 || dz > 0x20000 || df > 0x4000) cam_cut = true;
        }

        bool use_vis_cam = (!cam_cut && render_now_us > 0 && curr->state == 2u &&
                            prev->cam.locked_to_view_snake && curr->cam.locked_to_view_snake &&
                            a && s_snake_cache[curr->view_snake_idx].valid);
        if (!use_vis_cam) {
            s_vis_cam.valid = false;
        }

        if (!cam_cut) {
            if (use_vis_cam) {
                /* Native 60/120/144 Hz critically-damped visual camera (zero 21 Hz kinks or stop-go!) */
                const InterpSnakeCache *vs = &s_snake_cache[curr->view_snake_idx];
                const SnapSnake *cs_view   = &curr->snakes[curr->view_snake_idx];
                CSnake *s = GUEST_PTR(CSnake, vs->va);

                bool reset_cam = (!s_vis_cam.valid ||
                                  s_vis_cam.eng_va != curr->eng_va ||
                                  s_vis_cam.arena_va != curr->arena_va ||
                                  s_vis_cam.view_snake_idx != curr->view_snake_idx ||
                                  render_now_us < s_vis_cam.last_us ||
                                  (render_now_us - s_vis_cam.last_us) > 150000ull);
                if (reset_cam) {
                    s_vis_cam.valid          = true;
                    s_vis_cam.eng_va         = curr->eng_va;
                    s_vis_cam.arena_va       = curr->arena_va;
                    s_vis_cam.view_snake_idx = curr->view_snake_idx;
                    s_vis_cam.last_us        = render_now_us;
                    s_vis_cam.rot_x          = (double)lerp_angle_fx(prev->cam.rot_x, curr->cam.rot_x, t);
                    s_vis_cam.rot_y          = (double)lerp_angle_fx(prev->cam.rot_y, curr->cam.rot_y, t);
                    s_vis_cam.rot_z          = (double)lerp_angle_fx(prev->cam.rot_z, curr->cam.rot_z, t);
                    s_vis_cam.vel_rot_x      = 0.0;
                    s_vis_cam.vel_rot_y      = 0.0;
                    s_vis_cam.vel_rot_z      = 0.0;
                    s_vis_cam.rewind_off_x   = 0.0;
                    s_vis_cam.rewind_off_y   = 0.0;
                    s_vis_cam.rewind_off_z   = 0.0;
                    s_pending_rewind_va      = 0;
                } else {
                    double dt = (double)(render_now_us - s_vis_cam.last_us) * 1e-6;
                    if (dt > 0.05) dt = 0.05;
                    s_vis_cam.last_us = render_now_us;

                    /* Zero-lag lock to interpolated head position; absorb ONLY genuine Corner Grace
                     * rewind jumps with a fast exponentially decaying residual offset so straight runs
                     * and turns have strictly 0 camera-vs-snake slippage! */
                    if (s_pending_rewind_va == vs->va) {
                        double dx = s_pending_rewind_dx;
                        double dy = s_pending_rewind_dy;
                        double dz = s_pending_rewind_dz;
                        if (wrap_x && arena_w_fp > 0) {
                            double half = (double)arena_w_fp * 0.5;
                            if (dx >  half) dx -= (double)arena_w_fp;
                            else if (dx < -half) dx += (double)arena_w_fp;
                        }
                        if (wrap_z && arena_h_fp > 0) {
                            double half = (double)arena_h_fp * 0.5;
                            if (dz >  half) dz -= (double)arena_h_fp;
                            else if (dz < -half) dz += (double)arena_h_fp;
                        }
                        if (fabs(dx) < 16384.0 && fabs(dy) < 16384.0 && fabs(dz) < 16384.0) {
                            s_vis_cam.rewind_off_x += dx;
                            s_vis_cam.rewind_off_y += dy;
                            s_vis_cam.rewind_off_z += dz;
                        }
                        s_pending_rewind_va = 0;
                    }
                    if (dt > 0.0) {
                        if (fabs(s_vis_cam.rewind_off_x) > 0.25 ||
                            fabs(s_vis_cam.rewind_off_y) > 0.25 ||
                            fabs(s_vis_cam.rewind_off_z) > 0.25) {
                            double decay = exp(-dt / 0.028);
                            s_vis_cam.rewind_off_x *= decay;
                            s_vis_cam.rewind_off_y *= decay;
                            s_vis_cam.rewind_off_z *= decay;
                        } else {
                            s_vis_cam.rewind_off_x = 0.0;
                            s_vis_cam.rewind_off_y = 0.0;
                            s_vis_cam.rewind_off_z = 0.0;
                        }
                    }

                    double u = clampd((double)(g_cfg.ctrl_cam_stiffness - 35) / 65.0, 0.0, 1.0);
                    double tau_rot = 0.115 * pow(0.028 / 0.115, u);
                    double tau_xz  = 0.055;

                    bool is_chase = (curr->cam_mode == 6u || curr->cam_mode == 7u ||
                                     (curr->cam_mode == 10u && curr->play_substate == 2u));

                    double target_rx, target_ry, target_rz;
                    if (is_chase) {
                        TFixed cam_gx = vs->head_pos.x + (TFixed)llround(s_vis_cam.rewind_off_x);
                        if (arena_w_fp > 0) {
                            if (wrap_x) {
                                while (cam_gx < 0) cam_gx += arena_w_fp;
                                while (cam_gx >= arena_w_fp) cam_gx -= arena_w_fp;
                            } else {
                                if (cam_gx < 0) cam_gx = 0;
                                if (cam_gx >= arena_w_fp) cam_gx = arena_w_fp - 1;
                            }
                        }
                        target_rx = (double)vs->head_rot.x - ((curr->cam_mode == 10u) ? 327.0 : 0.0);
                        target_rz = (double)(-arena_get_roll_angle(a, cam_gx));

                        if (g_cfg.ctrl_steer_mode == 1) {
                            target_ry = 0.0; /* Rock-solid North-Up Fixed Cam */
                        } else {
                            double mesh_yaw = (double)vs->head_rot.y + (double)s->iTiltAngle;
                            double dir_yaw  = (double)cs_view->target_rot_y + (double)s->iTiltAngle;
                            double lead = g_cfg.ctrl_low_latency
                                        ? 1.0
                                        : clampd((double)g_cfg.ctrl_turn_snap / 100.0, 0.0, 1.0);
                            target_ry = wrap_angle_4096(mesh_yaw + wrap_angle_4096(dir_yaw - mesh_yaw) * lead);
                        }
                    } else {
                        target_rx = (double)lerp_angle_fx(prev->cam.rot_x, curr->cam.rot_x, t);
                        target_ry = (g_cfg.ctrl_steer_mode == 1)
                                  ? 0.0
                                  : (double)lerp_angle_fx(prev->cam.rot_y, curr->cam.rot_y, t);
                        target_rz = (double)lerp_angle_fx(prev->cam.rot_z, curr->cam.rot_z, t);
                    }

                    smooth_damp_angle(&s_vis_cam.rot_x, &s_vis_cam.vel_rot_x, target_rx, tau_xz, dt);
                    smooth_damp_angle(&s_vis_cam.rot_y, &s_vis_cam.vel_rot_y, target_ry, tau_rot, dt);
                    smooth_damp_angle(&s_vis_cam.rot_z, &s_vis_cam.vel_rot_z, target_rz, tau_xz, dt);
                }

                TVector4 cam_grid_pos;
                cam_grid_pos.x = vs->head_pos.x + (TFixed)llround(s_vis_cam.rewind_off_x);
                cam_grid_pos.y = vs->head_pos.y + (TFixed)llround(s_vis_cam.rewind_off_y);
                cam_grid_pos.z = vs->head_pos.z + (TFixed)llround(s_vis_cam.rewind_off_z);
                cam_grid_pos.w = FX_ONE;
                if (arena_w_fp > 0) {
                    if (wrap_x) {
                        while (cam_grid_pos.x < 0) cam_grid_pos.x += arena_w_fp;
                        while (cam_grid_pos.x >= arena_w_fp) cam_grid_pos.x -= arena_w_fp;
                    } else {
                        if (cam_grid_pos.x < 0) cam_grid_pos.x = 0;
                        if (cam_grid_pos.x >= arena_w_fp) cam_grid_pos.x = arena_w_fp - 1;
                    }
                }
                if (arena_h_fp > 0 && wrap_z) {
                    while (cam_grid_pos.z < 0) cam_grid_pos.z += arena_h_fp;
                    while (cam_grid_pos.z >= arena_h_fp) cam_grid_pos.z -= arena_h_fp;
                }

                TVector4 head_w;
                eval_snake_head_world(a, curr->arena_va, &cam_grid_pos, &vs->head_rot, s->iTiltAngle, &head_w);
                r->iCamPosX = -head_w.x;
                r->iCamPosY = -head_w.y;
                r->iCamPosZ = -head_w.z;
                r->iCamPosW = FX_ONE;

                r->iCamRotX = (TFixed)llround(s_vis_cam.rot_x);
                r->iCamRotY = (TFixed)llround(s_vis_cam.rot_y);
                r->iCamRotZ = (TFixed)llround(s_vis_cam.rot_z);
            } else {
                if (prev->cam.locked_to_view_snake && curr->cam.locked_to_view_snake &&
                    a && s_snake_cache[curr->view_snake_idx].valid) {
                    /* Compute camera position directly from interpolated view_snake head on curved arena! */
                    const InterpSnakeCache *vs = &s_snake_cache[curr->view_snake_idx];
                    CSnake *s = GUEST_PTR(CSnake, vs->va);
                    TVector4 head_w;
                    eval_snake_head_world(a, curr->arena_va, &vs->head_pos, &vs->head_rot, s->iTiltAngle, &head_w);
                    r->iCamPosX = -head_w.x;
                    r->iCamPosY = -head_w.y;
                    r->iCamPosZ = -head_w.z;
                    r->iCamPosW = FX_ONE;
                } else {
                    r->iCamPosX = lerp_fx(prev->cam.pos_x, curr->cam.pos_x, t);
                    r->iCamPosY = lerp_fx(prev->cam.pos_y, curr->cam.pos_y, t);
                    r->iCamPosZ = lerp_fx(prev->cam.pos_z, curr->cam.pos_z, t);
                    r->iCamPosW = FX_ONE;
                }

                r->iCamRotX = lerp_angle_fx(prev->cam.rot_x, curr->cam.rot_x, t);
                r->iCamRotY = lerp_angle_fx(prev->cam.rot_y, curr->cam.rot_y, t);
                r->iCamRotZ = lerp_angle_fx(prev->cam.rot_z, curr->cam.rot_z, t);
            }

            r->iCamTiltX     = lerp_angle_fx(prev->cam.tilt_x, curr->cam.tilt_x, t);
            r->iCamTiltY     = lerp_angle_fx(prev->cam.tilt_y, curr->cam.tilt_y, t);
            r->iCamTiltZ     = lerp_angle_fx(prev->cam.tilt_z, curr->cam.tilt_z, t);
            r->iCamShakeRotX = lerp_angle_fx(prev->cam.shake_rot_x, curr->cam.shake_rot_x, t);
            r->iCamShakeRotY = lerp_angle_fx(prev->cam.shake_rot_y, curr->cam.shake_rot_y, t);
            r->iCamShakeRotZ = lerp_angle_fx(prev->cam.shake_rot_z, curr->cam.shake_rot_z, t);
            r->iCamFollowDistZ = lerp_fx(prev->cam.follow_dist_z, curr->cam.follow_dist_z, t);
            r->iCamOffsetX   = lerp_fx(prev->cam.offset_x, curr->cam.offset_x, t);
            r->iCamOffsetY   = lerp_fx(prev->cam.offset_y, curr->cam.offset_y, t);
            r->iCamOffsetZ   = lerp_fx(prev->cam.offset_z, curr->cam.offset_z, t);

            if (prev->cam.focal_dist != curr->cam.focal_dist &&
                prev->cam.focal_dist > 0x100 && curr->cam.focal_dist > 0x100 &&
                abs(curr->cam.focal_dist - prev->cam.focal_dist) < 0x100000) {
                r->iFocalDist = lerp_fx(prev->cam.focal_dist, curr->cam.focal_dist, t);
                if (r->iFocalDist != 0) {
                    int32_t k = 0x40000000 / r->iFocalDist;
                    r->iProjMatrix.m[3][2] = (TFixed)(((int64_t)FX_ONE * (int64_t)k) >> 18);
                }
            }
            if (prev->cam.viewport_mat.m[0][0] != curr->cam.viewport_mat.m[0][0] &&
                abs(curr->cam.viewport_mat.m[0][0] - prev->cam.viewport_mat.m[0][0]) < 0x40000) {
                TFixed vsc = lerp_fx(prev->cam.viewport_mat.m[0][0], curr->cam.viewport_mat.m[0][0], t);
                mat4_set_scale(&r->iViewportMatrix, vsc);
                r->iViewportMatrix.m[0][3] = lerp_fx(prev->cam.viewport_mat.m[0][3], curr->cam.viewport_mat.m[0][3], t);
                r->iViewportMatrix.m[1][3] = lerp_fx(prev->cam.viewport_mat.m[1][3], curr->cam.viewport_mat.m[1][3], t);
            }

            rend_update_camera(r);
        }
    } else {
        s_vis_cam.valid = false;
    }

    /* ---- 4. Pickups (spin, spawn scale, shards & curved surface re-projection) ---- */
    if (a && use_prev) {
        bool arena_surface_moved = (a->iMorphing != 0) ||
                                   (a->iCenterPos.x != curr->arena_center.x) ||
                                   (a->iCenterPos.z != curr->arena_center.z);
        for (int i = 0; i < curr->num_pickups; i++) {
            const SnapPickup *cp = &curr->pickups[i];
            if (!pickup_live_in_arena(a, cp)) continue;
            CPickup *p = GUEST_PTR(CPickup, cp->va);

            if (arena_surface_moved) {
                project_pickup_world_pos(a, curr->arena_va, p);
            }

            /* Find matching pickup in prev snapshot */
            const SnapPickup *pp = NULL;
            if (i < prev->num_pickups && prev->pickups[i].va == cp->va) {
                pp = &prev->pickups[i];
            } else {
                for (int j = 0; j < prev->num_pickups; j++) {
                    if (prev->pickups[j].va == cp->va) { pp = &prev->pickups[j]; break; }
                }
            }
            if (!pp || pp->type != cp->type || pp->collected != cp->collected ||
                pp->grid_pos.x != cp->grid_pos.x || pp->grid_pos.y != cp->grid_pos.y ||
                pp->grid_pos.z != cp->grid_pos.z) {
                continue;
            }

            p->iRot.y      = lerp_angle_fx(pp->rot.y, cp->rot.y, t);
            p->iRot.z      = lerp_angle_fx(pp->rot.z, cp->rot.z, t);
            p->iSpawnScale = lerp_fx(pp->spawn_scale, cp->spawn_scale, t);
            if (cp->collected) {
                p->iShardSpinAngle = lerp_angle_fx(pp->shard_spin, cp->shard_spin, t);
                for (int k = 0; k < 24; k++) {
                    p->iShardOffset[k] = lerp_vec3(&pp->shard_offset[k], &cp->shard_offset[k], t);
                }
            }
        }
    }

    /* ---- 5. BIX enemies (Hunter & Blocker) ---- */
    if (a && use_prev) {
        for (int i = 0; i < curr->num_bix; i++) {
            const SnapBix *cb = &curr->bix[i];
            if (!bix_live_in_arena(a, cb)) continue;
            CBixBase *b = GUEST_PTR(CBixBase, cb->va);

            const SnapBix *pb = NULL;
            for (int j = 0; j < prev->num_bix; j++) {
                if (prev->bix[j].va == cb->va && prev->bix[j].vtable == cb->vtable) {
                    pb = &prev->bix[j];
                    break;
                }
            }
            if (pb && pb->alive && cb->alive) {
                b->iWorldPos = lerp_grid_world_pos(&pb->world_pos, &cb->world_pos, t,
                                                   arena_w_fp, arena_h_fp, wrap_x, wrap_z);
                b->iAngle    = lerp_angle_fx(pb->angle, cb->angle, t);
            }
            /* Rebuild matrix on interpolated curved surface */
            rebuild_bix_matrix(b, a, curr->arena_va);
        }
    }

    /* ---- 6. WorldAnimEffects (keep glued to curved arena surface) ---- */
    if (a && use_prev) {
        for (int i = 0; i < curr->num_wanims; i++) {
            const SnapWorldAnim *cw = &curr->wanims[i];
            if (!wanim_live_in_arena(a, cw->va)) continue;
            CWorldAnimEffect *wa = GUEST_PTR(CWorldAnimEffect, cw->va);
            uint32_t mx_va = arena_get_curve_matrix_x(a, curr->arena_va, wa->iSurfacePos.x);
            wa->iWorldMatrix = *GUEST_PTR(const TMatrix4x4, mx_va);
            arena_set_curve_matrix_z(a, &wa->iWorldMatrix, wa->iSurfacePos.z);
            wa->iWorldMatrix.m[1][1] = (wa->iSurfacePos.y <= 0) ? -FX_ONE : FX_ONE;
        }
    }

    /* ---- 7. UI Menu Items (sub-pixel smooth slide, scale & glow pulse) ---- */
    if (use_prev) {
        for (int i = 0; i < curr->num_menu_items; i++) {
            const SnapMenuItem *cm = &curr->menu_items[i];
            if (!va_valid(cm->va, 0x12Cu)) continue;

            const SnapMenuItem *pm = NULL;
            for (int j = 0; j < prev->num_menu_items; j++) {
                if (prev->menu_items[j].va == cm->va) { pm = &prev->menu_items[j]; break; }
            }
            if (!pm) continue;

            TFixed scale = lerp_fx(pm->scale, cm->scale, t);
            TFixed y_fp  = lerp_fx(pm->y_fp,  cm->y_fp,  t);
            TFixed fade  = lerp_fx(pm->fade,  cm->fade,  t);
            TFixed pulse = lerp_fx(pm->pulse, cm->pulse, t);

            mem_w32(cm->va + 0xF8u,  (uint32_t)scale);
            mem_w32(cm->va + 0x104u, (uint32_t)y_fp);
            mem_w32(cm->va + 0x118u, (uint32_t)fade);
            mem_w32(cm->va + 0x11Cu, (uint32_t)pulse);

            if (pm->y_fp != cm->y_fp || pm->scale != cm->scale) {
                int32_t y_int = (int32_t)llround((double)y_fp / 4096.0);
                int32_t h_fp  = scale * cm->orig_h;
                if (h_fp < (4 << 12)) h_fp = (4 << 12);
                int32_t h_int = (int32_t)llround((double)h_fp / 4096.0);
                if (h_int < 4) h_int = 4;
                mem_w32(cm->va + 0x08u, (uint32_t)y_int);
                mem_w32(cm->va + 0x14u, (uint32_t)h_int);
                menu_item_build_all_verts_fp(cm->va, y_fp, h_fp);
            }
        }
    }

    /* ---- 8. Scrolling Menu Background (sub-pixel smooth!) ---- */
    s_menu_bg_valid = false;
    if (curr->menu_bg_enabled) {
        if (use_prev && prev->menu_bg_enabled) {
            int32_t dx = curr->menu_bg_x - prev->menu_bg_x;
            if (dx > 88)       dx -= 0xB0;
            else if (dx < -88) dx += 0xB0;

            int32_t dy = curr->menu_bg_y - prev->menu_bg_y;
            if (dy > 103)       dy -= 0xCE;
            else if (dy < -103) dy += 0xCE;

            float fx = (float)prev->menu_bg_x + (float)dx * t;
            while (fx < -176.0f) fx += 176.0f;
            while (fx > 0.0f)    fx -= 176.0f;

            float fy = (float)prev->menu_bg_y + (float)dy * t;
            uint32_t flip = prev->menu_bg_flip;
            while (fy < -206.0f) { fy += 206.0f; flip ^= 1u; }
            while (fy > 0.0f)    { fy -= 206.0f; flip ^= 1u; }

            s_menu_bg_ix    = (int32_t)floorf(fx);
            s_menu_bg_iy    = (int32_t)floorf(fy);
            s_menu_bg_fx    = fx - (float)s_menu_bg_ix;
            s_menu_bg_fy    = fy - (float)s_menu_bg_iy;
            s_menu_bg_flip  = flip;
            s_menu_bg_valid = true;
        } else {
            s_menu_bg_ix    = curr->menu_bg_x;
            s_menu_bg_iy    = curr->menu_bg_y;
            s_menu_bg_fx    = 0.0f;
            s_menu_bg_fy    = 0.0f;
            s_menu_bg_flip  = curr->menu_bg_flip;
            s_menu_bg_valid = true;
        }
    }

    /* ---- 9. HUD Banners & Sprite Bars ---- */
    if (use_prev) {
        if (prev->hud.s0_active && curr->hud.s0_active && prev->hud.s0_phase == curr->hud.s0_phase) {
            mem_w32(eng_va + 0x18AB0u, (uint32_t)lerp_fx(prev->hud.s0_scale, curr->hud.s0_scale, t));
            mem_w32(eng_va + 0x18AB4u, (uint32_t)lerp_fx(prev->hud.s0_fade,  curr->hud.s0_fade,  t));
        }
        if (prev->hud.s1_active && curr->hud.s1_active && prev->hud.s1_phase == curr->hud.s1_phase) {
            mem_w32(eng_va + 0x18AD0u, (uint32_t)lerp_fx(prev->hud.s1_scale, curr->hud.s1_scale, t));
            mem_w32(eng_va + 0x18AD4u, (uint32_t)lerp_fx(prev->hud.s1_fade,  curr->hud.s1_fade,  t));
        }
        if (prev->hud.s3_active && curr->hud.s3_active && prev->hud.s3_phase == curr->hud.s3_phase) {
            mem_w32(eng_va + 0x18B10u, (uint32_t)lerp_fx(prev->hud.s3_val,   curr->hud.s3_val,   t));
        }
        if (curr->hud.boost_bar_va && prev->hud.boost_bar_va == curr->hud.boost_bar_va &&
            va_valid(curr->hud.boost_bar_va, sizeof(CSpriteBar))) {
            GUEST_PTR(CSpriteBar, curr->hud.boost_bar_va)->iCurVal =
                lerp_fx(prev->hud.boost_cur, curr->hud.boost_cur, t);
        }
        if (curr->hud.health_bar_va && prev->hud.health_bar_va == curr->hud.health_bar_va &&
            va_valid(curr->hud.health_bar_va, sizeof(CSpriteBar))) {
            GUEST_PTR(CSpriteBar, curr->hud.health_bar_va)->iCurVal =
                lerp_fx(prev->hud.health_cur, curr->hud.health_cur, t);
        }
    }

    /* ---- 10. Fade & Pulsing BG FX ---- */
    s_subframe_fx = curr->fx;
    if (use_prev) {
        if (prev->fx.fade_active && curr->fx.fade_active && prev->fx.fade_white == curr->fx.fade_white) {
            if (fabsf(curr->fx.fade_alpha - prev->fx.fade_alpha) <= 0.5f) {
                s_subframe_fx.fade_alpha = lerpf(prev->fx.fade_alpha, curr->fx.fade_alpha, t);
            }
        } else if (!prev->fx.fade_active && curr->fx.fade_active) {
            /* Ramp up from 0 only when a fade-out begins near clear; a fade-in starts at full opacity */
            if (curr->fx.fade_alpha <= 0.5f) {
                s_subframe_fx.fade_alpha = lerpf(0.0f, curr->fx.fade_alpha, t);
            }
        } else if (prev->fx.fade_active && !curr->fx.fade_active) {
            /* Ramp down to 0 only when a fade-in finishes near clear; a finished fade-out must not flash clear */
            if (prev->fx.fade_alpha <= 0.5f) {
                s_subframe_fx.fade_active = true;
                s_subframe_fx.fade_white  = prev->fx.fade_white;
                s_subframe_fx.fade_alpha  = lerpf(prev->fx.fade_alpha, 0.0f, t);
            }
        }

        if (prev->fx.bg_pulse_active && curr->fx.bg_pulse_active) {
            s_subframe_fx.bg_pulse_r = lerpf(prev->fx.bg_pulse_r, curr->fx.bg_pulse_r, t);
            s_subframe_fx.bg_pulse_g = lerpf(prev->fx.bg_pulse_g, curr->fx.bg_pulse_g, t);
            s_subframe_fx.bg_pulse_b = lerpf(prev->fx.bg_pulse_b, curr->fx.bg_pulse_b, t);
        }
    }
}

static void restore_authoritative_scene(const SceneSnapshot *curr) {
    uint32_t eng_va  = curr->eng_va;
    uint32_t rend_va = curr->rend_va;

    /* 1. Camera / CRenderer3D */
    if (va_valid(rend_va, sizeof(CRenderer3D))) {
        CRenderer3D *r = GUEST_PTR(CRenderer3D, rend_va);
        r->iViewProjMatrix = curr->cam.view_proj_mat;
        r->iViewportMatrix = curr->cam.viewport_mat;
        r->iProjMatrix     = curr->cam.proj_mat;
        r->iViewMatrix     = curr->cam.view_mat;
        r->iCamPosX        = curr->cam.pos_x;
        r->iCamPosY        = curr->cam.pos_y;
        r->iCamPosZ        = curr->cam.pos_z;
        r->iCamPosW        = curr->cam.pos_w;
        r->iCamFollowDistZ = curr->cam.follow_dist_z;
        r->iCamRotX        = curr->cam.rot_x;
        r->iCamRotY        = curr->cam.rot_y;
        r->iCamRotZ        = curr->cam.rot_z;
        r->iFocalDist      = curr->cam.focal_dist;
        r->iCamTiltX       = curr->cam.tilt_x;
        r->iCamTiltY       = curr->cam.tilt_y;
        r->iCamTiltZ       = curr->cam.tilt_z;
        r->iCamOffsetX     = curr->cam.offset_x;
        r->iCamOffsetY     = curr->cam.offset_y;
        r->iCamOffsetZ     = curr->cam.offset_z;
        r->iCamShakeRotX   = curr->cam.shake_rot_x;
        r->iCamShakeRotY   = curr->cam.shake_rot_y;
        r->iCamShakeRotZ   = curr->cam.shake_rot_z;
        r->iCamShakeX      = curr->cam.shake_x;
        r->iClearWhite     = curr->cam.clear_white;
    }

    /* 2. Arena */
    CArena *a = NULL;
    if (curr->has_arena && curr->arena_gen == s_arena_generation &&
        va_valid(curr->arena_va, sizeof(CArena)) && mem_r32(curr->arena_va) == VTABLE_CARENA) {
        a = GUEST_PTR(CArena, curr->arena_va);
        a->iCurrentSide   = curr->arena_cur_side;
        a->iCenterPos     = curr->arena_center;
        a->iMorphParam    = curr->arena_morph_param;
        a->iPulseVal      = curr->arena_pulse_val;
        a->iPulseScaleMat = curr->arena_pulse_mat;
        a->iPulseGreen    = curr->arena_pulse_green;
        a->iPulseRed      = curr->arena_pulse_red;
        if (s_saved_curve_count > 0 && s_saved_curve_count == a->iWidth + 3 &&
            va_valid(a->iCurveMatrices, (uint32_t)s_saved_curve_count * sizeof(TMatrix4x4))) {
            memcpy(GUEST_PTR(TMatrix4x4, a->iCurveMatrices), s_saved_curve_mats,
                   (size_t)s_saved_curve_count * sizeof(TMatrix4x4));
        }
    }
    s_saved_curve_count = 0;

    /* 3. Snakes, attachments, popups, explosions */
    for (int i = 0; i < MAX_SNAKES; i++) {
        const SnapSnake *cs = &curr->snakes[i];
        if (!cs->va || !va_valid(cs->va, sizeof(CSnake))) continue;
        CSnake *s = GUEST_PTR(CSnake, cs->va);

        s->iTiltAngle      = cs->tilt_angle;
        s->iFlashPhase     = cs->flash_phase;
        s->iSavedScale     = cs->saved_scale;
        s->iMultFlashScale = cs->mult_flash_scale;
        memcpy(s->iChainScore.iPopupScales, cs->chain_popup_scales, sizeof(cs->chain_popup_scales));
        memcpy(s->iTotalScore.iPopupScales, cs->total_popup_scales, sizeof(cs->total_popup_scales));

        if (cs->orbit_va && va_valid(cs->orbit_va, sizeof(CSnakeOrbitFX))) {
            CSnakeOrbitFX *fx = GUEST_PTR(CSnakeOrbitFX, cs->orbit_va);
            fx->base.iWorldMatrix = cs->orbit_mat;
            fx->base.iHeadYaw     = cs->orbit_yaw;
        }
        if (cs->compass_va && va_valid(cs->compass_va, sizeof(CSnakeCompass))) {
            CSnakeCompass *c = GUEST_PTR(CSnakeCompass, cs->compass_va);
            c->base.iWorldMatrix = cs->compass_mat;
            c->base.iHeadYaw     = cs->compass_yaw;
            c->iSpinAngle        = cs->compass_spin;
            c->iSweepAngle       = cs->compass_sweep;
        }
        if (cs->exp.active && va_valid(cs->exp.va, 0xF88u)) {
            memcpy(mem_ptr(cs->exp.va + 0x004u), cs->exp.spark_verts, sizeof(cs->exp.spark_verts));
            memcpy(mem_ptr(cs->exp.va + 0xCDCu), cs->exp.debris_pos,  sizeof(cs->exp.debris_pos));
            mem_w32(cs->exp.va + 0xF74u, (uint32_t)cs->exp.scale);
            mem_w32(cs->exp.va + 0xF64u, (uint32_t)cs->exp.spin);
        }
    }

    /* 4. Pickups */
    for (int i = 0; i < curr->num_pickups; i++) {
        const SnapPickup *cp = &curr->pickups[i];
        if (!pickup_live_in_arena(a, cp)) continue;
        CPickup *p = GUEST_PTR(CPickup, cp->va);
        p->iWorldPos   = cp->world_pos;
        p->iRot        = cp->rot;
        p->iSpawnScale = cp->spawn_scale;
        if (cp->collected) {
            p->iShardSpinAngle = cp->shard_spin;
            memcpy(p->iShardOffset, cp->shard_offset, sizeof(cp->shard_offset));
        }
    }

    /* 5. BIX enemies */
    for (int i = 0; i < curr->num_bix; i++) {
        const SnapBix *cb = &curr->bix[i];
        if (!bix_live_in_arena(a, cb)) continue;
        CBixBase *b = GUEST_PTR(CBixBase, cb->va);
        b->iWorldPos    = cb->world_pos;
        b->iAngle       = cb->angle;
        b->iWorldMatrix = cb->world_mat;
    }

    /* 6. WorldAnims */
    for (int i = 0; i < curr->num_wanims; i++) {
        const SnapWorldAnim *cw = &curr->wanims[i];
        if (!wanim_live_in_arena(a, cw->va)) continue;
        GUEST_PTR(CWorldAnimEffect, cw->va)->iWorldMatrix = cw->world_mat;
    }

    /* 7. UI Menu items */
    for (int i = 0; i < curr->num_menu_items; i++) {
        const SnapMenuItem *cm = &curr->menu_items[i];
        if (!va_valid(cm->va, 0x12Cu)) continue;
        mem_w32(cm->va + 0x08u,  (uint32_t)cm->y_int);
        mem_w32(cm->va + 0x14u,  (uint32_t)cm->h_int);
        mem_w32(cm->va + 0xF8u,  (uint32_t)cm->scale);
        mem_w32(cm->va + 0x104u, (uint32_t)cm->y_fp);
        mem_w32(cm->va + 0x118u, (uint32_t)cm->fade);
        mem_w32(cm->va + 0x11Cu, (uint32_t)cm->pulse);
        memcpy(mem_ptr(cm->va + 0x24u), cm->verts, sizeof(cm->verts));
    }

    /* 8. HUD banners & bars */
    if (va_valid(eng_va, 0x18B30u)) {
        mem_w32(eng_va + 0x18AB0u, (uint32_t)curr->hud.s0_scale);
        mem_w32(eng_va + 0x18AB4u, (uint32_t)curr->hud.s0_fade);
        mem_w32(eng_va + 0x18AD0u, (uint32_t)curr->hud.s1_scale);
        mem_w32(eng_va + 0x18AD4u, (uint32_t)curr->hud.s1_fade);
        mem_w32(eng_va + 0x18B10u, (uint32_t)curr->hud.s3_val);
    }
    if (curr->hud.boost_bar_va && va_valid(curr->hud.boost_bar_va, sizeof(CSpriteBar))) {
        GUEST_PTR(CSpriteBar, curr->hud.boost_bar_va)->iCurVal = curr->hud.boost_cur;
    }
    if (curr->hud.health_bar_va && va_valid(curr->hud.health_bar_va, sizeof(CSpriteBar))) {
        GUEST_PTR(CSpriteBar, curr->hud.health_bar_va)->iCurVal = curr->hud.health_cur;
    }
}

/* ================= Public Lifecycle & Query API ================= */

void interp_reset(void) {
    s_arena_generation++;
    gpu3d_mark_arena_tick();
    memset(s_snaps, 0, sizeof(s_snaps));
    memset(&s_last_authoritative_fx, 0, sizeof(s_last_authoritative_fx));
    memset(&s_subframe_fx, 0, sizeof(s_subframe_fx));
    memset(s_snake_cache, 0, sizeof(s_snake_cache));
    memset(&s_vis_cam, 0, sizeof(s_vis_cam));
    s_pending_rewind_va = 0;
    s_curr_idx          = 0;
    s_has_prev          = false;
    s_saved_curve_count = 0;
    s_pending_tick_us   = 0;
    s_pending_period_us = 46875ull;
    s_ideal_tick_us     = 0;
    s_period_us         = 46875ull;
    s_external_clock    = false;
    s_timing_epoch++;
    g_interp_subframe   = false;
    g_interp_alpha      = 1.0f;
    g_gl_bg_spr_a       = 0u;
    g_gl_bg_spr_b       = 0u;
    g_gl_sprite_subpx_x = 0.0f;
    g_gl_sprite_subpx_y = 0.0f;
}

void interp_on_arena_reset(uint32_t arena_va) {
    s_arena_generation++;
    gpu3d_mark_arena_tick();
    for (int i = 0; i < 2; i++) {
        if (s_snaps[i].valid && (arena_va == 0u || s_snaps[i].arena_va == arena_va)) {
            s_snaps[i].valid       = false;
            s_snaps[i].has_arena   = false;
            s_snaps[i].num_pickups = 0;
            s_snaps[i].num_bix     = 0;
            s_snaps[i].num_wanims  = 0;
        }
    }
    s_has_prev          = false;
    s_saved_curve_count = 0;
    s_vis_cam.valid     = false;
    s_pending_rewind_va = 0;
}

void interp_reset_timing(void) {
    memset(&s_vis_cam, 0, sizeof(s_vis_cam));
    s_pending_rewind_va = 0;
    s_has_prev          = false;
    s_pending_tick_us   = 0;
    s_pending_period_us = 46875ull;
    s_ideal_tick_us     = 0;
    s_period_us         = 46875ull;
    s_timing_epoch++;
    g_interp_subframe   = false;
    g_interp_alpha      = 1.0f;
    g_gl_bg_spr_a       = 0u;
    g_gl_bg_spr_b       = 0u;
    g_gl_sprite_subpx_x = 0.0f;
    g_gl_sprite_subpx_y = 0.0f;
}

bool interp_is_active(void) {
    return !g_rt.use_virtual_time && g_cfg.interp_60fps && gl_renderer_is_ready();
}

bool interp_can_render(void) {
    return interp_is_active() && s_snaps[s_curr_idx].valid &&
           s_snaps[s_curr_idx].arena_gen == s_arena_generation;
}

bool interp_has_snapshot(void) {
    return s_snaps[s_curr_idx].valid &&
           s_snaps[s_curr_idx].arena_gen == s_arena_generation;
}

void interp_set_tick_clock(uint64_t ideal_tick_us, uint64_t period_us) {
    s_pending_tick_us   = ideal_tick_us;
    s_pending_period_us = (period_us > 1000ull) ? period_us : 46875ull;
}

void interp_set_tick_clock_from_timer(uint64_t ideal_tick_us, uint64_t period_us) {
    if (s_external_clock) return;
    interp_set_tick_clock(ideal_tick_us, period_us);
}

void interp_set_external_clock(bool enabled) {
    s_external_clock = enabled;
}

uint32_t interp_get_timing_epoch(void) {
    return s_timing_epoch;
}

uint64_t interp_get_period_us(void) {
    return s_period_us > 1000ull ? s_period_us : 46875ull;
}

void interp_record_render_fx(const InterpRenderFx *fx) {
    if (fx) s_last_authoritative_fx = *fx;
}

void interp_get_subframe_fx(InterpRenderFx *out_fx) {
    if (out_fx) *out_fx = s_subframe_fx;
}

void interp_on_tick_end(uint32_t eng_va) {
    gpu3d_mark_arena_tick();
    if (!gl_renderer_is_ready()) return;

    int prev_idx = s_curr_idx;
    if (s_snaps[prev_idx].valid) {
        s_curr_idx ^= 1;
        s_has_prev = true;
    }

    capture_scene(&s_snaps[s_curr_idx], eng_va);

    /* Latch phase-locked clock atomically with the new snapshot */
    if (s_pending_tick_us > 0) {
        s_ideal_tick_us = s_pending_tick_us;
        s_period_us     = s_pending_period_us;
    } else {
        s_ideal_tick_us = rt_now_us();
        s_period_us     = 46875ull;
    }
}

void interp_notify_snake_rewind(uint32_t snake_va, const TVector4 *old_head, const TVector4 *new_head) {
    if (!old_head || !new_head) return;
    s_pending_rewind_va = snake_va;
    s_pending_rewind_dx = (double)(old_head->x - new_head->x);
    s_pending_rewind_dy = (double)(old_head->y - new_head->y);
    s_pending_rewind_dz = (double)(old_head->z - new_head->z);
}

float interp_compute_alpha(uint64_t now_us) {
    if (!s_has_prev || s_ideal_tick_us == 0 || s_period_us < 1000ull) return 1.0f;
    if (now_us <= s_ideal_tick_us) return 0.0f;
    double elapsed = (double)(now_us - s_ideal_tick_us);
    double a = elapsed / (double)s_period_us;
    if (a < 0.0) a = 0.0;
    if (a > 1.0) a = 1.0;
    return (float)a;
}

static void interp_render_frame_internal(Cpu *cpu, float alpha, uint64_t render_now_us) {
    const SceneSnapshot *curr = &s_snaps[s_curr_idx];
    const SceneSnapshot *prev = s_has_prev ? &s_snaps[s_curr_idx ^ 1] : NULL;
    if (!curr->valid || curr->arena_gen != s_arena_generation || !gl_renderer_is_ready()) return;

    alpha = clampf(alpha, 0.0f, 1.0f);

    /* Preserve CPU registers around re-entrant DrawFrame */
    uint32_t saved_r[16];
    memcpy(saved_r, cpu->r, sizeof(saved_r));

    g_interp_subframe   = true;
    g_interp_alpha      = alpha;
    g_gl_bg_spr_a       = 0u;
    g_gl_bg_spr_b       = 0u;
    g_gl_sprite_subpx_x = 0.0f;
    g_gl_sprite_subpx_y = 0.0f;

    apply_interpolated_scene(prev, curr, alpha, render_now_us);

    /* Re-run real decompiled 3D engine (DrawFrame -> build & sort display list) */
    cpu->r[0]  = curr->eng_va;
    cpu->r[14] = 0xDEAD0000u;
    recomp_call(cpu, 0x10017730u);

    /* Render fresh 3D display list natively on GPU */
    gl_renderer_render_display_list(cpu, curr->rend_va);

    /* Restore exact authoritative post-tick guest memory */
    restore_authoritative_scene(curr);

    g_interp_subframe   = false;
    g_gl_bg_spr_a       = 0u;
    g_gl_bg_spr_b       = 0u;
    g_gl_sprite_subpx_x = 0.0f;
    g_gl_sprite_subpx_y = 0.0f;

    memcpy(cpu->r, saved_r, sizeof(saved_r));
    g_rt.gl_frame_ready = true;
}

void interp_render_frame(Cpu *cpu, float alpha) {
    interp_render_frame_internal(cpu, alpha, 0ull);
}

void interp_render_frame_at(Cpu *cpu, uint64_t now_us) {
    interp_render_frame_internal(cpu, interp_compute_alpha(now_us), now_us);
}

/* ================= Decomp Pose Query Hooks ================= */

static inline const InterpSnakeCache *find_snake_cache(const CSnake *s) {
    uint32_t va = (uint32_t)((const uint8_t *)s - g_ram_mem) + GUEST_RAM_BASE;
    for (int i = 0; i < MAX_SNAKES; i++) {
        if (s_snake_cache[i].va == va && s_snake_cache[i].valid) {
            return &s_snake_cache[i];
        }
    }
    return NULL;
}

bool interp_get_snake_head(const CSnake *s, TVector4 *out_pos, TVector4 *out_rot) {
    if (!g_interp_subframe) return false;
    const InterpSnakeCache *sc = find_snake_cache(s);
    if (!sc) return false;
    if (out_pos) *out_pos = sc->head_pos;
    if (out_rot) *out_rot = sc->head_rot;
    return true;
}

bool interp_get_snake_ring(const CSnake *s, int32_t ring_slot, TVector4 *out_pos, TVector4 *out_rot, TFixed *out_scale) {
    if (!g_interp_subframe) return false;
    const InterpSnakeCache *sc = find_snake_cache(s);
    if (!sc || ring_slot < 0 || ring_slot >= sc->num_rings) return false;
    if (out_pos)   *out_pos   = sc->ring_pos[ring_slot];
    if (out_rot)   *out_rot   = sc->ring_rot[ring_slot];
    if (out_scale) *out_scale = sc->ring_scale[ring_slot];
    return true;
}

bool interp_get_snake_cam_target(const CSnake *s, TVector4 *out_pos) {
    if (!g_interp_subframe) return false;
    const InterpSnakeCache *sc = find_snake_cache(s);
    if (!sc) return false;
    if (out_pos) *out_pos = sc->cam_target_pos;
    return true;
}

bool interp_get_snake_glow_tile(const CSnake *s, TVector4 *out_grid) {
    if (!g_interp_subframe || !g_cfg.ctrl_low_latency) return false;
    const InterpSnakeCache *sc = find_snake_cache(s);
    if (!sc || !sc->hold_target_tile) return false;
    if (out_grid) *out_grid = sc->held_head_grid;
    return true;
}

uint32_t interp_suppressed_tile_bits(int32_t side, TFixed gx, TFixed gz) {
    if (!g_interp_subframe || !g_cfg.ctrl_low_latency) return 0u;
    uint32_t mask = 0u;
    for (int i = 0; i < MAX_SNAKES; i++) {
        const InterpSnakeCache *sc = &s_snake_cache[i];
        if (!sc->valid || !sc->hold_target_tile) continue;
        if (sc->held_target_side == side &&
            sc->held_target_grid.x == gx &&
            sc->held_target_grid.z == gz) {
            mask |= (0x01000000u << sc->player_idx);
        }
    }
    return mask;
}

bool interp_get_orbit_phase(const CSnakeOrbitFX *fx, float *out_phase) {
    if (!g_interp_subframe) return false;
    uint32_t va = (uint32_t)((const uint8_t *)fx - g_ram_mem) + GUEST_RAM_BASE;
    for (int i = 0; i < MAX_SNAKES; i++) {
        if (s_snake_cache[i].orbit_valid && s_snake_cache[i].orbit_va == va) {
            if (out_phase) *out_phase = s_snake_cache[i].orbit_phase;
            return true;
        }
    }
    return false;
}

bool interp_get_menu_bg_scroll(uint32_t eng_va, int32_t *out_ix, int32_t *out_iy,
                               float *out_fx, float *out_fy, uint32_t *out_flip) {
    (void)eng_va;
    if (!g_interp_subframe || !s_menu_bg_valid) return false;
    if (out_ix)   *out_ix   = s_menu_bg_ix;
    if (out_iy)   *out_iy   = s_menu_bg_iy;
    if (out_fx)   *out_fx   = s_menu_bg_fx;
    if (out_fy)   *out_fy   = s_menu_bg_fy;
    if (out_flip) *out_flip = s_menu_bg_flip;
    return true;
}
