#ifndef SNAKES_DECOMP_MATH3D_H
#define SNAKES_DECOMP_MATH3D_H

#include "snakes_types.h"
#include "../runtime/cpu.h"

/* ================= Standalone Decompiled 3D Math API ================= */

/* Trig & Fixed-Point Scalar Math (0x1003A128..0x1003A660) */
TFixed   math_trig_lut_lookup(int out_col, int in_col, int32_t target);
TFixed   math_trig_eval(int func_col, TFixed angle); /* col: 1=tan, 2=sin, 3=cos */
TFixed   math_atan(TFixed val);
TFixed   math_asin(TFixed val);
TFixed   math_acos(TFixed val);
uint32_t math_isqrt_u32(uint32_t x);
TFixed   math_angle_diff(TFixed a0, TFixed a1);
TFixed   math_acos_ratio(TFixed num, TFixed den);
TFixed   math_fixed_sqrt(TFixed x);
int32_t  math_fixed_isqrt_int(TFixed x);

static inline TFixed math_tan(TFixed angle) { return math_trig_eval(1, angle); }
static inline TFixed math_sin(TFixed angle) { return math_trig_eval(2, angle); }
static inline TFixed math_cos(TFixed angle) { return math_trig_eval(3, angle); }

/* 4x4 Fixed-Point Matrix Operations (0x1003A664..0x1003BD70) */
void mat4_add(TMatrix4x4 *out, const TMatrix4x4 *a, const TMatrix4x4 *b);
void mat4_sub(TMatrix4x4 *out, const TMatrix4x4 *a, const TMatrix4x4 *b);
void mat4_transpose(TMatrix4x4 *out, const TMatrix4x4 *a);
void mat4_mul(TMatrix4x4 *out, const TMatrix4x4 *a, const TMatrix4x4 *b); /* out = b * a (engine convention) */
void mat4_scale_scalar(TMatrix4x4 *out, const TMatrix4x4 *a, TFixed s);
void mat4_set_rotate_x(TMatrix4x4 *m, TFixed angle);
void mat4_set_rotate_y(TMatrix4x4 *m, TFixed angle);
void mat4_set_rotate_z(TMatrix4x4 *m, TFixed angle);
void mat4_set_scale(TMatrix4x4 *m, TFixed s);
void mat4_set_translate(TMatrix4x4 *m, TFixed x, TFixed y, TFixed z);
void mat4_set_translation_xyz(TMatrix4x4 *m, TFixed x, TFixed y, TFixed z);
void mat4_set_translation_vec(TMatrix4x4 *m, const TVector4 *v);

/* Vector & Geometry Operations (0x1003BEE8..0x1003CA74, 0x10094BEC, 0x10095104) */
TFixed vec3_dot(const TVector4 *a, const TVector4 *b);
void   vec3_div_eq(TVector4 *v, TFixed s);
TFixed geom_point_to_line_dist_sq(const TVector4 *p, const TVector4 *a, const TVector4 *b);
TFixed geom_point_to_line_dist(const TVector4 *p, const TVector4 *a, const TVector4 *b);
bool   geom_point_near_segment(const TVector4 *p, const TVector4 *a, const TVector4 *b, TFixed max_dist_sq);
bool   geom_intersect_segments_xz(const TVector4 *a1, const TVector4 *a2,
                                  const TVector4 *b1, const TVector4 *b2, TVector4 *out_hit);

void mat4_mul_vec4(const TMatrix4x4 *m, TVector4 *out, const TVector4 *v);
void mat4_mul_vec3_affine(const TMatrix4x4 *m, TVector4 *out, const TVector4 *v);
void mat4_mul_vec2_affine(const TMatrix4x4 *m, TVector4 *out, const TVector4 *v);

/* ================= ARM ABI Bridge Wrappers (for incremental live swap) ================= */
bool decomp_math_trig_lut_lookup(Cpu *cpu);    /* 0x1003A128 */
bool decomp_math_trig_eval(Cpu *cpu);          /* 0x1003A28C */
bool decomp_math_atan(Cpu *cpu);               /* 0x1003A330 */
bool decomp_math_asin(Cpu *cpu);               /* 0x1003A35C */
bool decomp_math_acos(Cpu *cpu);               /* 0x1003A388 */
bool decomp_math_isqrt_u32(Cpu *cpu);          /* 0x1003A3B8 */
bool decomp_math_angle_diff(Cpu *cpu);         /* 0x1003A410 */
bool decomp_math_acos_ratio(Cpu *cpu);         /* 0x1003A474 */
bool decomp_math_fixed_sqrt(Cpu *cpu);         /* 0x1003A504 */
bool decomp_math_fixed_isqrt_int(Cpu *cpu);    /* 0x1003A5EC */
bool decomp_mat4_add(Cpu *cpu);                /* 0x1003A664 */
bool decomp_mat4_sub(Cpu *cpu);                /* 0x1003A86C */
bool decomp_mat4_transpose(Cpu *cpu);          /* 0x1003AA74 */
bool decomp_mat4_mul_ret(Cpu *cpu);            /* 0x1003AB7C */
bool decomp_mat4_scale_scalar(Cpu *cpu);       /* 0x1003AF60 */
bool decomp_mat4_mul_fast(Cpu *cpu);           /* 0x1003B1E8 */
bool decomp_mat4_set_rotate_x(Cpu *cpu);       /* 0x1003BA2C */
bool decomp_mat4_set_rotate_y(Cpu *cpu);       /* 0x1003BAD4 */
bool decomp_mat4_set_rotate_z(Cpu *cpu);       /* 0x1003BB74 */
bool decomp_mat4_set_scale(Cpu *cpu);          /* 0x1003BC1C */
bool decomp_mat4_set_translate(Cpu *cpu);      /* 0x1003BC74 */
bool decomp_mat4_set_translation_xyz(Cpu *cpu);/* 0x1003BCE8 */
bool decomp_mat4_set_translation_vec(Cpu *cpu);/* 0x1003BD58 */
bool decomp_geom_point_to_line_dist(Cpu *cpu); /* 0x1003BEE8 */
bool decomp_geom_point_to_line_dist_sq(Cpu *cpu); /* 0x1003BF0C */
bool decomp_geom_point_near_segment(Cpu *cpu); /* 0x1003C12C */
bool decomp_geom_intersect_segments_xz(Cpu *cpu); /* 0x1003C36C */
bool decomp_mat4_mul_vec4_ret(Cpu *cpu);       /* 0x1003C718 */
bool decomp_mat4_mul_vec4(Cpu *cpu);           /* 0x1003C848 */
bool decomp_mat4_mul_vec3_affine(Cpu *cpu);    /* 0x1003C934 */
bool decomp_mat4_mul_vec2_affine(Cpu *cpu);    /* 0x1003C9F4 */
bool decomp_vec3_div_eq(Cpu *cpu);             /* 0x10094BEC */
bool decomp_vec3_dot(Cpu *cpu);                /* 0x10095104 */

#endif /* SNAKES_DECOMP_MATH3D_H */
