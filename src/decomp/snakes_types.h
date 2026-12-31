#ifndef SNAKES_DECOMP_TYPES_H
#define SNAKES_DECOMP_TYPES_H

#include <stdint.h>
#include <stdbool.h>
#include "../runtime/mem.h"

/* ================= Q20.12 Fixed-Point Arithmetic ================= */
typedef int32_t TFixed;

#define FX_SHIFT 12
#define FX_ONE   0x1000   /* 4096 = 1.0 */
#define FX_HALF  0x0800   /* 2048 = 0.5 (or 180 deg in angle space) */
#define FX_QUART 0x0400   /* 1024 = 0.25 (or 90 deg in angle space) */

static inline TFixed fx_mul(TFixed a, TFixed b) {
    return (TFixed)(((int64_t)a * (int64_t)b) >> 12);
}

/* Matches ARMv4T reciprocal divide: inv = (1<<30) / b; (a * inv) >> 18 */
static inline TFixed fx_div(TFixed a, TFixed b) {
    int32_t inv = (int32_t)(0x40000000 / b);
    return (TFixed)(((int64_t)a * (int64_t)inv) >> 18);
}

static inline float fx_to_float(TFixed v) {
    return (float)v * (1.0f / 4096.0f);
}

static inline TFixed float_to_fx(float f) {
    return (TFixed)(f * 4096.0f);
}

/* ================= 3D Math Types (Exact 32-bit Guest Layout) ================= */
typedef struct TVector4 {
    TFixed x, y, z, w;
} TVector4;

_Static_assert(sizeof(TVector4) == 16, "TVector4 must be 16 bytes");

typedef struct TMatrix4x4 {
    TFixed m[4][4];
} TMatrix4x4;

_Static_assert(sizeof(TMatrix4x4) == 64, "TMatrix4x4 must be 64 bytes");

/* Helper to access guest memory as a typed C struct (host & guest are both LE) */
#define GUEST_PTR(T, addr) ((T *)mem_ptr((uint32_t)(addr)))

#endif /* SNAKES_DECOMP_TYPES_H */
