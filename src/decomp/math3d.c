/* Clean-room decompilation of Snakes (6r45_1.app) 3D Fixed-Point Math Library
 * Covers: 0x1003A128..0x1003CA74 + 0x10095104 (32 functions)
 */
#include "math3d.h"
#include "math3d_lut.h"
#include <string.h>

/* ================= Trig & Fixed-Point Scalar Math ================= */

/* sub_1003A128: Binary search on kTrigLut[][in_col] with linear interpolation of out_col */
TFixed math_trig_lut_lookup(int out_col, int in_col, int32_t target) {
    int idx = 128;
    int step = 128;

    if (in_col == 3) {
        /* Column 3 (cos) is monotonically decreasing from 4096 -> 0 */
        while (step != 0) {
            int32_t v = kTrigLut[idx][3];
            if (v == target) break;
            if (v > target) idx += step;
            else            idx -= step;
            step >>= 1;
        }
    } else {
        /* Columns 0 (angle), 1 (tan), 2 (sin) are monotonically increasing */
        while (step != 0) {
            int32_t v = kTrigLut[idx][in_col];
            if (v == target) break;
            if (v < target) idx += step;
            else            idx -= step;
            step >>= 1;
        }
    }

    if (step > 0) {
        return kTrigLut[idx][out_col];
    }

    int32_t v0 = kTrigLut[idx][in_col];
    int dir;
    if (v0 < target) dir = (in_col == 3) ? -1 :  1;
    else             dir = (in_col == 3) ?  1 : -1;

    int idx2 = (idx + dir) & 0xFF;
    int32_t dy = (kTrigLut[idx2][out_col] - kTrigLut[idx][out_col]) * dir;
    int32_t dx = (kTrigLut[idx2][in_col]  - v0) * dir;
    int32_t dt = (target - v0) * dir;
    return kTrigLut[idx][out_col] + (int32_t)((dt * dy) / dx);
}

/* sub_1003A28C: Evaluate tan(1), sin(2), or cos(3) for Q20.12 turn angle (0x1000 = 360 deg) */
TFixed math_trig_eval(int func_col, TFixed angle) {
    uint32_t a = (uint32_t)angle & 0xFFFu;
    int q = (int)(a >> 10);
    int32_t val = 0;

    switch (q) {
        case 0: val = math_trig_lut_lookup(func_col, 0, (int32_t)a); break;
        case 1: val = math_trig_lut_lookup(func_col, 0, 0x800 - (int32_t)a); break;
        case 2: val = math_trig_lut_lookup(func_col, 0, (int32_t)a - 0x800); break;
        case 3: val = math_trig_lut_lookup(func_col, 0, 0x1000 - (int32_t)a); break;
        default: break;
    }
    return kTrigQuadSign[q][func_col] * val;
}

/* sub_1003A330: atan(val) in Q20.12 turns */
TFixed math_atan(TFixed val) {
    int32_t av = (val < 0) ? -val : val;
    TFixed ang = math_trig_lut_lookup(0, 1, av);
    return (val < 0) ? -ang : ang;
}

/* sub_1003A35C: asin(val) in Q20.12 turns */
TFixed math_asin(TFixed val) {
    int32_t av = (val < 0) ? -val : val;
    TFixed ang = math_trig_lut_lookup(0, 2, av);
    return (val < 0) ? -ang : ang;
}

/* sub_1003A388: acos(val) in [0 .. 0x800] */
TFixed math_acos(TFixed val) {
    int32_t av = (val < 0) ? -val : val;
    TFixed ang = math_trig_lut_lookup(0, 3, av);
    return (val < 0) ? (0x800 - ang) : ang;
}

/* sub_1003A3B8: Unsigned integer square root (2 Newton-Raphson iterations) */
uint32_t math_isqrt_u32(uint32_t x) {
    int bits = 0;
    uint32_t t = x;
    while (t != 0) {
        bits++;
        t >>= 1;
    }
    uint32_t g = x >> (bits >> 1);
    g = (g + x / g) >> 1;
    g = (g + x / g) >> 1;
    return g;
}

/* sub_1003A410: Shortest signed angle delta (a1 - a0) wrapped to [-0x800 .. +0x800] */
TFixed math_angle_diff(TFixed a0, TFixed a1) {
    TFixed d = a1 - a0;
    while (d > 0x800)  d -= 0x1000;
    while (d < -0x800) d += 0x1000;
    return d;
}

/* sub_1003A474: acos(num / den) with domain clamping */
TFixed math_acos_ratio(TFixed num, TFixed den) {
    if (den == 0) return 0;
    TFixed ratio = fx_div(num, den);
    if (ratio >  FX_ONE) return 0;
    if (ratio < -FX_ONE) return FX_HALF;
    return math_acos(ratio);
}

/* sub_1003A504: Fixed-point Q20.12 square root (2 Newton-Raphson steps) */
TFixed math_fixed_sqrt(TFixed x) {
    if (x == 0) return 0;
    int exp = -12;
    int32_t t = x;
    while (t > 0) {
        t >>= 1;
        exp++;
    }
    TFixed g;
    if (exp <= 0) g = x << ((-exp) >> 1);
    else          g = x >> (exp >> 1);

    g = (g + fx_div(x, g)) >> 1;
    g = (g + fx_div(x, g)) >> 1;
    return g;
}

/* sub_1003A5EC: Integer square root of floor(x) */
int32_t math_fixed_isqrt_int(TFixed x) {
    if (x == 0) return 0;
    int32_t n = x >> 12;
    int bits = 0;
    int32_t t = n;
    while (t > 0) {
        t >>= 1;
        bits++;
    }
    int32_t g = n >> (bits >> 1);
    g = (g + n / g) >> 1;
    g = (g + n / g) >> 1;
    return g;
}

/* ================= 4x4 Fixed-Point Matrix Operations ================= */

/* sub_1003A664 */
void mat4_add(TMatrix4x4 *out, const TMatrix4x4 *a, const TMatrix4x4 *b) {
    TMatrix4x4 tmp;
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++)
            tmp.m[r][c] = a->m[r][c] + b->m[r][c];
    *out = tmp;
}

/* sub_1003A86C */
void mat4_sub(TMatrix4x4 *out, const TMatrix4x4 *a, const TMatrix4x4 *b) {
    TMatrix4x4 tmp;
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++)
            tmp.m[r][c] = a->m[r][c] - b->m[r][c];
    *out = tmp;
}

/* sub_1003AA74 */
void mat4_transpose(TMatrix4x4 *out, const TMatrix4x4 *a) {
    TMatrix4x4 tmp;
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++)
            tmp.m[r][c] = a->m[c][r];
    *out = tmp;
}

/* sub_1003AB7C & sub_1003B1E8:
 * Note Snakes engine parameter convention: out = B * A (row of b dotted with col of a).
 * Uses 64-bit SMLAL accumulation before single >> 12 shift (exact ARM precision).
 */
void mat4_mul(TMatrix4x4 *out, const TMatrix4x4 *a, const TMatrix4x4 *b) {
    TMatrix4x4 tmp;
    for (int r = 0; r < 4; r++) {
        int64_t b0 = b->m[r][0], b1 = b->m[r][1], b2 = b->m[r][2], b3 = b->m[r][3];
        for (int c = 0; c < 4; c++) {
            int64_t acc = b0 * a->m[0][c]
                        + b1 * a->m[1][c]
                        + b2 * a->m[2][c]
                        + b3 * a->m[3][c];
            tmp.m[r][c] = (TFixed)(acc >> 12);
        }
    }
    *out = tmp;
}

/* sub_1003AF60 */
void mat4_scale_scalar(TMatrix4x4 *out, const TMatrix4x4 *a, TFixed s) {
    TMatrix4x4 tmp;
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++)
            tmp.m[r][c] = fx_mul(a->m[r][c], s);
    *out = tmp;
}

/* sub_1003BA2C */
void mat4_set_rotate_x(TMatrix4x4 *m, TFixed angle) {
    TFixed c = math_cos(angle);
    TFixed s = math_sin(angle);
    memset(m, 0, sizeof(*m));
    m->m[0][0] = FX_ONE;
    m->m[1][1] = c;   m->m[1][2] = -s;
    m->m[2][1] = s;   m->m[2][2] =  c;
    m->m[3][3] = FX_ONE;
}

/* sub_1003BAD4 */
void mat4_set_rotate_y(TMatrix4x4 *m, TFixed angle) {
    TFixed c = math_cos(angle);
    TFixed s = math_sin(angle);
    memset(m, 0, sizeof(*m));
    m->m[0][0] =  c;  m->m[0][2] = s;
    m->m[1][1] = FX_ONE;
    m->m[2][0] = -s;  m->m[2][2] = c;
    m->m[3][3] = FX_ONE;
}

/* sub_1003BB74 */
void mat4_set_rotate_z(TMatrix4x4 *m, TFixed angle) {
    TFixed c = math_cos(angle);
    TFixed s = math_sin(angle);
    memset(m, 0, sizeof(*m));
    m->m[0][0] = c;   m->m[0][1] = -s;
    m->m[1][0] = s;   m->m[1][1] =  c;
    m->m[2][2] = FX_ONE;
    m->m[3][3] = FX_ONE;
}

/* sub_1003BC1C */
void mat4_set_scale(TMatrix4x4 *m, TFixed s) {
    memset(m, 0, sizeof(*m));
    m->m[0][0] = s;
    m->m[1][1] = s;
    m->m[2][2] = s;
    m->m[3][3] = FX_ONE;
}

/* sub_1003BC74 */
void mat4_set_translate(TMatrix4x4 *m, TFixed x, TFixed y, TFixed z) {
    memset(m, 0, sizeof(*m));
    m->m[0][0] = FX_ONE;  m->m[0][3] = x;
    m->m[1][1] = FX_ONE;  m->m[1][3] = y;
    m->m[2][2] = FX_ONE;  m->m[2][3] = z;
    m->m[3][3] = FX_ONE;
}

/* sub_1003BCE8 */
void mat4_set_translation_xyz(TMatrix4x4 *m, TFixed x, TFixed y, TFixed z) {
    m->m[0][3] = x;
    m->m[1][3] = y;
    m->m[2][3] = z;
}

/* sub_1003BD58 */
void mat4_set_translation_vec(TMatrix4x4 *m, const TVector4 *v) {
    m->m[0][3] = v->x;
    m->m[1][3] = v->y;
    m->m[2][3] = v->z;
}

/* ================= Vector & Geometry Operations ================= */

/* sub_10094BEC */
void vec3_div_eq(TVector4 *v, TFixed s) {
    v->x = fx_div(v->x, s);
    v->y = fx_div(v->y, s);
    v->z = fx_div(v->z, s);
}

/* sub_10095104 */
TFixed vec3_dot(const TVector4 *a, const TVector4 *b) {
    return fx_mul(a->x, b->x) + fx_mul(a->y, b->y) + fx_mul(a->z, b->z);
}

/* sub_1003BF0C: Squared distance from point p to infinite line (a -> b), or -1.0 if a == b */
TFixed geom_point_to_line_dist_sq(const TVector4 *p, const TVector4 *a, const TVector4 *b) {
    TVector4 ab = { b->x - a->x, b->y - a->y, b->z - a->z, FX_ONE };
    TVector4 pa = { a->x - p->x, a->y - p->y, a->z - p->z, FX_ONE };
    TVector4 cr = {
        fx_mul(ab.y, pa.z) - fx_mul(ab.z, pa.y),
        fx_mul(ab.z, pa.x) - fx_mul(ab.x, pa.z),
        fx_mul(ab.x, pa.y) - fx_mul(ab.y, pa.x),
        FX_ONE
    };
    TFixed denom = vec3_dot(&ab, &ab);
    if (denom == 0) return -FX_ONE;
    TFixed numer = vec3_dot(&cr, &cr);
    return fx_div(numer, denom);
}

/* sub_1003BEE8 */
TFixed geom_point_to_line_dist(const TVector4 *p, const TVector4 *a, const TVector4 *b) {
    return math_fixed_sqrt(geom_point_to_line_dist_sq(p, a, b));
}

/* sub_1003C12C: True if p projects inside segment (a..b) and dist^2 <= max_dist_sq */
bool geom_point_near_segment(const TVector4 *p, const TVector4 *a, const TVector4 *b, TFixed max_dist_sq) {
    TVector4 ap = { p->x - a->x, p->y - a->y, p->z - a->z, FX_ONE };
    TVector4 bp = { p->x - b->x, p->y - b->y, p->z - b->z, FX_ONE };
    TVector4 ab = { b->x - a->x, b->y - a->y, b->z - a->z, FX_ONE };
    if (vec3_dot(&ap, &ab) <= 0) return false;
    if (vec3_dot(&bp, &ab) >= 0) return false;
    return geom_point_to_line_dist_sq(p, a, b) <= max_dist_sq;
}

/* sub_1003C36C: 2D XZ intersection test between line (a1,a2) and segment [b1,b2] */
bool geom_intersect_segments_xz(const TVector4 *a1, const TVector4 *a2,
                                const TVector4 *b1, const TVector4 *b2, TVector4 *out_hit) {
    TFixed dax = a1->x - a2->x;
    TFixed daz = a1->z - a2->z;
    TFixed dbx = b1->x - b2->x;
    TFixed dbz = b1->z - b2->z;
    TFixed denom = fx_mul(dax, dbz) - fx_mul(daz, dbx);
    if (denom == 0) return false;

    TFixed det_a = fx_mul(a1->x, a2->z) - fx_mul(a1->z, a2->x);
    TFixed det_b = fx_mul(b1->x, b2->z) - fx_mul(b1->z, b2->x);
    TFixed ix = fx_div(fx_mul(det_a, dbx) - fx_mul(det_b, dax), denom);
    TFixed iz = fx_div(fx_mul(det_a, dbz) - fx_mul(det_b, daz), denom);

    TFixed min_x = (b2->x < b1->x) ? b2->x : b1->x;
    TFixed max_x = (b2->x < b1->x) ? b1->x : b2->x;
    if (ix < min_x || ix > max_x) return false;

    TFixed min_z = (b2->z < b1->z) ? b2->z : b1->z;
    TFixed max_z = (b2->z < b1->z) ? b1->z : b2->z;
    if (iz < min_z || iz > max_z) return false;

    if (out_hit) {
        out_hit->x = ix;
        out_hit->y = 0;
        out_hit->z = iz;
    }
    return true;
}

/* sub_1003C848 & sub_1003C718: Full 4x4 matrix * 4D vector (alias-safe, 64-bit SMLAL precision) */
void mat4_mul_vec4(const TMatrix4x4 *m, TVector4 *out, const TVector4 *v) {
    int64_t vx = v->x, vy = v->y, vz = v->z, vw = v->w;
    TVector4 res;
    res.x = (TFixed)((m->m[0][0] * vx + m->m[0][1] * vy + m->m[0][2] * vz + m->m[0][3] * vw) >> 12);
    res.y = (TFixed)((m->m[1][0] * vx + m->m[1][1] * vy + m->m[1][2] * vz + m->m[1][3] * vw) >> 12);
    res.z = (TFixed)((m->m[2][0] * vx + m->m[2][1] * vy + m->m[2][2] * vz + m->m[2][3] * vw) >> 12);
    res.w = (TFixed)((m->m[3][0] * vx + m->m[3][1] * vy + m->m[3][2] * vz + m->m[3][3] * vw) >> 12);
    *out = res;
}

/* sub_1003C934: Affine 3x4 transform (assumes v.w = 1.0, sets out.w = 1.0) */
void mat4_mul_vec3_affine(const TMatrix4x4 *m, TVector4 *out, const TVector4 *v) {
    int64_t vx = v->x, vy = v->y, vz = v->z;
    TFixed rx = (TFixed)((m->m[0][0] * vx + m->m[0][1] * vy + m->m[0][2] * vz) >> 12) + m->m[0][3];
    TFixed ry = (TFixed)((m->m[1][0] * vx + m->m[1][1] * vy + m->m[1][2] * vz) >> 12) + m->m[1][3];
    TFixed rz = (TFixed)((m->m[2][0] * vx + m->m[2][1] * vy + m->m[2][2] * vz) >> 12) + m->m[2][3];
    out->x = rx; out->y = ry; out->z = rz; out->w = FX_ONE;
}

/* sub_1003C9F4: Viewport 2D affine transform (writes only out.x, out.y; preserves z, w!) */
void mat4_mul_vec2_affine(const TMatrix4x4 *m, TVector4 *out, const TVector4 *v) {
    int64_t vx = v->x, vy = v->y, vz = v->z;
    TFixed rx = (TFixed)((m->m[0][0] * vx + m->m[0][1] * vy + m->m[0][2] * vz) >> 12) + m->m[0][3];
    TFixed ry = (TFixed)((m->m[1][0] * vx + m->m[1][1] * vy + m->m[1][2] * vz) >> 12) + m->m[1][3];
    out->x = rx;
    out->y = ry;
}

/* ================= ARM ABI Bridge Wrappers ================= */

bool decomp_math_trig_lut_lookup(Cpu *cpu) {
    cpu->r[0] = (uint32_t)math_trig_lut_lookup((int)cpu->r[0], (int)cpu->r[1], (int32_t)cpu->r[2]);
    return true;
}

bool decomp_math_trig_eval(Cpu *cpu) {
    cpu->r[0] = (uint32_t)math_trig_eval((int)cpu->r[0], (TFixed)cpu->r[1]);
    return true;
}

bool decomp_math_atan(Cpu *cpu) {
    cpu->r[0] = (uint32_t)math_atan((TFixed)cpu->r[0]);
    return true;
}

bool decomp_math_asin(Cpu *cpu) {
    cpu->r[0] = (uint32_t)math_asin((TFixed)cpu->r[0]);
    return true;
}

bool decomp_math_acos(Cpu *cpu) {
    cpu->r[0] = (uint32_t)math_acos((TFixed)cpu->r[0]);
    return true;
}

bool decomp_math_isqrt_u32(Cpu *cpu) {
    cpu->r[0] = math_isqrt_u32(cpu->r[0]);
    return true;
}

bool decomp_math_angle_diff(Cpu *cpu) {
    cpu->r[0] = (uint32_t)math_angle_diff((TFixed)cpu->r[0], (TFixed)cpu->r[1]);
    return true;
}

bool decomp_math_acos_ratio(Cpu *cpu) {
    cpu->r[0] = (uint32_t)math_acos_ratio((TFixed)cpu->r[0], (TFixed)cpu->r[1]);
    return true;
}

bool decomp_math_fixed_sqrt(Cpu *cpu) {
    TFixed x = (TFixed)mem_r32(cpu->r[0]);
    cpu->r[0] = (uint32_t)math_fixed_sqrt(x);
    return true;
}

bool decomp_math_fixed_isqrt_int(Cpu *cpu) {
    TFixed x = (TFixed)mem_r32(cpu->r[0]);
    cpu->r[0] = (uint32_t)math_fixed_isqrt_int(x);
    return true;
}

bool decomp_mat4_add(Cpu *cpu) {
    mat4_add(GUEST_PTR(TMatrix4x4, cpu->r[0]), GUEST_PTR(const TMatrix4x4, cpu->r[1]), GUEST_PTR(const TMatrix4x4, cpu->r[2]));
    return true;
}

bool decomp_mat4_sub(Cpu *cpu) {
    mat4_sub(GUEST_PTR(TMatrix4x4, cpu->r[0]), GUEST_PTR(const TMatrix4x4, cpu->r[1]), GUEST_PTR(const TMatrix4x4, cpu->r[2]));
    return true;
}

bool decomp_mat4_transpose(Cpu *cpu) {
    mat4_transpose(GUEST_PTR(TMatrix4x4, cpu->r[0]), GUEST_PTR(const TMatrix4x4, cpu->r[1]));
    return true;
}

bool decomp_mat4_mul_ret(Cpu *cpu) {
    mat4_mul(GUEST_PTR(TMatrix4x4, cpu->r[0]), GUEST_PTR(const TMatrix4x4, cpu->r[1]), GUEST_PTR(const TMatrix4x4, cpu->r[2]));
    return true;
}

bool decomp_mat4_scale_scalar(Cpu *cpu) {
    mat4_scale_scalar(GUEST_PTR(TMatrix4x4, cpu->r[0]), GUEST_PTR(const TMatrix4x4, cpu->r[1]), (TFixed)mem_r32(cpu->r[2]));
    return true;
}

bool decomp_mat4_mul_fast(Cpu *cpu) {
    mat4_mul(GUEST_PTR(TMatrix4x4, cpu->r[0]), GUEST_PTR(const TMatrix4x4, cpu->r[1]), GUEST_PTR(const TMatrix4x4, cpu->r[2]));
    return true;
}

bool decomp_mat4_set_rotate_x(Cpu *cpu) {
    mat4_set_rotate_x(GUEST_PTR(TMatrix4x4, cpu->r[0]), (TFixed)cpu->r[1]);
    return true;
}

bool decomp_mat4_set_rotate_y(Cpu *cpu) {
    mat4_set_rotate_y(GUEST_PTR(TMatrix4x4, cpu->r[0]), (TFixed)cpu->r[1]);
    return true;
}

bool decomp_mat4_set_rotate_z(Cpu *cpu) {
    mat4_set_rotate_z(GUEST_PTR(TMatrix4x4, cpu->r[0]), (TFixed)cpu->r[1]);
    return true;
}

bool decomp_mat4_set_scale(Cpu *cpu) {
    mat4_set_scale(GUEST_PTR(TMatrix4x4, cpu->r[0]), (TFixed)cpu->r[1]);
    return true;
}

bool decomp_mat4_set_translate(Cpu *cpu) {
    mat4_set_translate(GUEST_PTR(TMatrix4x4, cpu->r[0]), (TFixed)cpu->r[1], (TFixed)cpu->r[2], (TFixed)cpu->r[3]);
    return true;
}

bool decomp_mat4_set_translation_xyz(Cpu *cpu) {
    mat4_set_translation_xyz(GUEST_PTR(TMatrix4x4, cpu->r[0]), (TFixed)cpu->r[1], (TFixed)cpu->r[2], (TFixed)cpu->r[3]);
    return true;
}

bool decomp_mat4_set_translation_vec(Cpu *cpu) {
    mat4_set_translation_vec(GUEST_PTR(TMatrix4x4, cpu->r[0]), GUEST_PTR(const TVector4, cpu->r[1]));
    return true;
}

bool decomp_geom_point_to_line_dist(Cpu *cpu) {
    cpu->r[0] = (uint32_t)geom_point_to_line_dist(
        GUEST_PTR(const TVector4, cpu->r[0]),
        GUEST_PTR(const TVector4, cpu->r[1]),
        GUEST_PTR(const TVector4, cpu->r[2]));
    return true;
}

bool decomp_geom_point_to_line_dist_sq(Cpu *cpu) {
    cpu->r[0] = (uint32_t)geom_point_to_line_dist_sq(
        GUEST_PTR(const TVector4, cpu->r[0]),
        GUEST_PTR(const TVector4, cpu->r[1]),
        GUEST_PTR(const TVector4, cpu->r[2]));
    return true;
}

bool decomp_geom_point_near_segment(Cpu *cpu) {
    cpu->r[0] = geom_point_near_segment(
        GUEST_PTR(const TVector4, cpu->r[0]),
        GUEST_PTR(const TVector4, cpu->r[1]),
        GUEST_PTR(const TVector4, cpu->r[2]),
        (TFixed)cpu->r[3]) ? 1u : 0u;
    return true;
}

bool decomp_geom_intersect_segments_xz(Cpu *cpu) {
    uint32_t hit_addr = mem_r32(cpu->r[13]); /* 5th argument on ARM stack */
    TVector4 *hit = hit_addr ? GUEST_PTR(TVector4, hit_addr) : NULL;
    cpu->r[0] = geom_intersect_segments_xz(
        GUEST_PTR(const TVector4, cpu->r[0]),
        GUEST_PTR(const TVector4, cpu->r[1]),
        GUEST_PTR(const TVector4, cpu->r[2]),
        GUEST_PTR(const TVector4, cpu->r[3]),
        hit) ? 1u : 0u;
    return true;
}

bool decomp_mat4_mul_vec4_ret(Cpu *cpu) {
    mat4_mul_vec4(GUEST_PTR(const TMatrix4x4, cpu->r[1]), GUEST_PTR(TVector4, cpu->r[0]), GUEST_PTR(const TVector4, cpu->r[2]));
    return true;
}

bool decomp_mat4_mul_vec4(Cpu *cpu) {
    mat4_mul_vec4(GUEST_PTR(const TMatrix4x4, cpu->r[0]), GUEST_PTR(TVector4, cpu->r[1]), GUEST_PTR(const TVector4, cpu->r[2]));
    return true;
}

bool decomp_mat4_mul_vec3_affine(Cpu *cpu) {
    mat4_mul_vec3_affine(GUEST_PTR(const TMatrix4x4, cpu->r[0]), GUEST_PTR(TVector4, cpu->r[1]), GUEST_PTR(const TVector4, cpu->r[2]));
    return true;
}

bool decomp_mat4_mul_vec2_affine(Cpu *cpu) {
    mat4_mul_vec2_affine(GUEST_PTR(const TMatrix4x4, cpu->r[0]), GUEST_PTR(TVector4, cpu->r[1]), GUEST_PTR(const TVector4, cpu->r[2]));
    return true;
}

bool decomp_vec3_div_eq(Cpu *cpu) {
    vec3_div_eq(GUEST_PTR(TVector4, cpu->r[0]), (TFixed)mem_r32(cpu->r[1]));
    return true;
}

bool decomp_vec3_dot(Cpu *cpu) {
    cpu->r[0] = (uint32_t)vec3_dot(GUEST_PTR(const TVector4, cpu->r[0]), GUEST_PTR(const TVector4, cpu->r[1]));
    return true;
}
