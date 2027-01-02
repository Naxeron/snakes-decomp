/*
 * Clean-room C decompilation of Snakes (6r45_1.app) CExplosion & CSparkFX
 * particle systems (0x1006A0C4..0x1006C173, 9 functions).
 */
#include "particles.h"
#include "../runtime/mem.h"
#include "../runtime/interp.h"

extern void recomp_call(Cpu *cpu, uint32_t addr);

#define IMP_CBASE_CTOR          0x10092D4Cu
#define IMP_CBASE_DTOR          0x10092D6Cu
#define IMP_MEM_FILLZ           0x10092E2Cu
#define IMP_MATH_RAND           0x1009300Cu

#define FN_REND_SET_ZBIAS       0x1002D0B8u
#define FN_REND_BEGIN_VERTS     0x1002D0CCu
#define FN_REND_UPLOAD_VERTS    0x1002D12Cu
#define FN_REND_FLUSH_STATE     0x1002D504u
#define FN_REND_SUBMIT_PRIM     0x10033EC8u
#define FN_TRIG_LOOKUP          0x1003A28Cu
#define FN_MTX_MUL_OUT          0x1003AB7Cu
#define FN_MTX_MUL_ASSIGN       0x1003B1E8u
#define FN_MTX_SET_ROTY         0x1003BAD4u
#define FN_MTX_SET_ROTZ         0x1003BB74u
#define FN_MTX_SET_SCALE        0x1003BC1Cu
#define FN_MTX_SET_TRANS        0x1003BD58u
#define FN_ARENA_CELL_POS       0x1003E794u
#define FN_ARENA_CELL_MTX       0x10045490u
#define FN_ARENA_APPLY_CURVE    0x100459CCu

#define VTBL_EXPLOSION          0x1009B208u
#define VTBL_SPARKFX            0x1009B76Cu

static inline int32_t fp12_mul(int32_t a, int32_t b) {
    return (int32_t)(((int64_t)a * (int64_t)b) >> 12);
}

static inline int32_t fp18_mul(int32_t a, int32_t b) {
    return (int32_t)(((int64_t)a * (int64_t)b) >> 18);
}

static void init_vec4_array(uint32_t addr, uint32_t count) {
    for (uint32_t i = 0; i < count; i++) {
        uint32_t p = addr + i * 16u;
        mem_w32(p + 0u, 0);
        mem_w32(p + 4u, 0);
        mem_w32(p + 8u, 0);
        mem_w32(p + 12u, 0x1000u);
    }
}

static void write_identity_mtx(uint32_t addr) {
    for (uint32_t i = 0; i < 16; i++) {
        mem_w32(addr + i * 4u, (i % 5 == 0) ? 0x1000u : 0u);
    }
}

static void write_zero_mtx(uint32_t addr) {
    for (uint32_t i = 0; i < 16; i++) {
        mem_w32(addr + i * 4u, 0);
    }
}

static void copy_words(uint32_t dst, uint32_t src, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) {
        mem_w32(dst + i * 4u, mem_r32(src + i * 4u));
    }
}

/* =========================================================================
 * CExplosion (0x1006A0C4..0x1006B41F)
 * ========================================================================= */

/* 0x1006A0C4: CExplosion::CExplosion(const TVec4 &pos, int angleY, CArena *arena, uint32_t color) */
bool decomp_explosion_ctor(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t pos_ptr = cpu->r[1];
    uint32_t angle_y = cpu->r[2];
    uint32_t arena = cpu->r[3];
    uint32_t color = mem_r32(cpu->r[13]);

    recomp_call(cpu, IMP_CBASE_CTOR);
    mem_w32(self, VTBL_EXPLOSION);

    init_vec4_array(self + 0x004u, 96);  /* 3 spark rings x 32 verts */
    init_vec4_array(self + 0x604u, 48);  /* 3 spark rings x 16 velocities */
    init_vec4_array(self + 0x904u, 1);   /* origin pos */
    mem_w32(self + 0x914u, 0);
    init_vec4_array(self + 0x91Cu, 60);  /* 20 debris triangles x 3 verts */
    init_vec4_array(self + 0xCDCu, 20);  /* 20 debris centroids */
    init_vec4_array(self + 0xE1Cu, 20);  /* 20 debris velocities */
    init_vec4_array(self + 0xF5Cu, 1);
    mem_w32(self + 0xF74u, 0);

    mem_w32(self + 0xF6Cu, color);
    mem_w32(self + 0x914u, angle_y);
    copy_words(self + 0x904u, pos_ptr, 4);
    mem_w32(self + 0xF78u, arena);

    /* 15 control vertices forming a 5-sided tapered burst shell */
    static const int32_t ctrl_pts[15][4] = {
        { -0x0C00, -0x1800, 0x0000, 0x1000 },
        {  0x0C00, -0x1800, 0x0000, 0x1000 },
        {  0x1800, -0x0800, 0x0000, 0x1000 },
        {  0x0000,  0x0800, 0x0000, 0x1000 },
        { -0x1800, -0x0800, 0x0000, 0x1000 },
        { -0x2000, -0x2000, 0x2C00, 0x1000 },
        {  0x2000, -0x2000, 0x2C00, 0x1000 },
        {  0x3000, -0x1000, 0x2C00, 0x1000 },
        {  0x0000,  0x1000, 0x2C00, 0x1000 },
        { -0x3000, -0x1000, 0x2C00, 0x1000 },
        {  0x0000, -0x0400, 0x7000, 0x1000 },
        {  0x0000, -0x0400, 0x7000, 0x1000 },
        {  0x0000, -0x0400, 0x7000, 0x1000 },
        {  0x0000, -0x0400, 0x7000, 0x1000 },
        {  0x0000, -0x0400, 0x7000, 0x1000 },
    };
    static const int32_t tri_idx[30] = {
        0, 1, 5,  5, 1, 6,  1, 2, 6,  6, 2, 7,  7, 2, 3,
        7, 3, 8,  8, 3, 4,  4, 9, 8,  4, 0, 9,  9, 0, 5
    };

    uint32_t dst = self + 0x91Cu;
    for (int band = 0; band < 2; band++) {
        for (int k = 0; k < 30; k++) {
            int p = band * 5 + tri_idx[k];
            mem_w32(dst + 0u, (uint32_t)ctrl_pts[p][0]);
            mem_w32(dst + 4u, (uint32_t)ctrl_pts[p][1]);
            mem_w32(dst + 8u, (uint32_t)ctrl_pts[p][2]);
            mem_w32(dst + 12u, (uint32_t)ctrl_pts[p][3]);
            dst += 16u;
        }
    }

    const int32_t inv3 = (int32_t)(0x40000000 / 0x3000);
    for (uint32_t t = 0; t < 20; t++) {
        uint32_t tri_base = self + 0x91Cu + t * 48u;
        int32_t sx = 0, sy = 0, sz = 0;
        for (uint32_t v = 0; v < 3; v++) {
            uint32_t vp = tri_base + v * 16u;
            int32_t vx = fp12_mul((int32_t)mem_r32(vp + 0u), 0x400);
            int32_t vy = fp12_mul((int32_t)mem_r32(vp + 4u), 0x400);
            int32_t vz = fp12_mul((int32_t)mem_r32(vp + 8u), 0x400);
            mem_w32(vp + 0u, (uint32_t)vx);
            mem_w32(vp + 4u, (uint32_t)vy);
            mem_w32(vp + 8u, (uint32_t)vz);
            sx += vx;
            sy += vy;
            sz += vz;
        }
        int32_t cx = fp18_mul(sx, inv3);
        int32_t cy = fp18_mul(sy, inv3);
        int32_t cz = fp18_mul(sz, inv3);
        uint32_t cp = self + 0xCDCu + t * 16u;
        mem_w32(cp + 0u, (uint32_t)cx);
        mem_w32(cp + 4u, (uint32_t)cy);
        mem_w32(cp + 8u, (uint32_t)cz);
        mem_w32(cp + 12u, 0x1000u);

        for (uint32_t v = 0; v < 3; v++) {
            uint32_t vp = tri_base + v * 16u;
            mem_w32(vp + 0u, (uint32_t)((int32_t)mem_r32(vp + 0u) - cx));
            mem_w32(vp + 4u, (uint32_t)((int32_t)mem_r32(vp + 4u) - cy));
            mem_w32(vp + 8u, (uint32_t)((int32_t)mem_r32(vp + 8u) - cz));
        }

        uint32_t velp = self + 0xE1Cu + t * 16u;
        mem_w32(velp + 0u, (uint32_t)fp12_mul(cx, 0xC00));
        mem_w32(velp + 4u, (uint32_t)fp12_mul(cy + 0x380, 0xC00));
        mem_w32(velp + 8u, (uint32_t)fp12_mul(cz - 0xE00, 0xC00));
    }

    /* Generate 48 randomized spark-line velocities across 3 rings */
    for (uint32_t k = 0; k <= 0x5F; k += 2) {
        uint32_t p0 = self + 0x004u + k * 16u;
        uint32_t p1 = p0 + 16u;
        mem_w32(p0 + 0u, 0); mem_w32(p0 + 4u, 0); mem_w32(p0 + 8u, 0); mem_w32(p0 + 12u, 0x1000u);
        mem_w32(p1 + 0u, 0); mem_w32(p1 + 4u, 0); mem_w32(p1 + 8u, 0); mem_w32(p1 + 12u, 0x1000u);

        uint32_t vel_base = self + 0x604u + (k >> 1) * 16u;

        uint32_t eng = mem_r32(mem_r32(self + 0xF78u) + 0xF3E0u);
        cpu->r[0] = eng + 0x1D00u;
        recomp_call(cpu, IMP_MATH_RAND);
        int32_t r1 = (int32_t)cpu->r[0] % 20;
        int32_t vy = ((r1 - 10) << 12) / 5;
        mem_w32(vel_base + 4u, (uint32_t)vy);

        eng = mem_r32(mem_r32(self + 0xF78u) + 0xF3E0u);
        cpu->r[0] = eng + 0x1D00u;
        recomp_call(cpu, IMP_MATH_RAND);
        int32_t ang = (int32_t)cpu->r[0] % 0x1000;

        eng = mem_r32(mem_r32(self + 0xF78u) + 0xF3E0u);
        cpu->r[0] = eng + 0x1D00u;
        recomp_call(cpu, IMP_MATH_RAND);
        int32_t r3 = (int32_t)cpu->r[0] % 100;
        int32_t spd = 0x1000 + ((r3 << 12) / 100);

        cpu->r[0] = 3;
        cpu->r[1] = (uint32_t)ang;
        recomp_call(cpu, FN_TRIG_LOOKUP);
        mem_w32(vel_base + 0u, (uint32_t)fp12_mul((int32_t)cpu->r[0], spd));

        cpu->r[0] = 2;
        cpu->r[1] = (uint32_t)ang;
        recomp_call(cpu, FN_TRIG_LOOKUP);
        mem_w32(vel_base + 8u, (uint32_t)fp12_mul((int32_t)cpu->r[0], spd));
    }

    mem_w32(self + 0x918u, 0);
    mem_w8(self + 0xF70u, 0);
    mem_w32(self + 0xF74u, 0x1000u);
    mem_w32(self + 0xF7Cu, 0xFFFFFFFFu);
    mem_w32(self + 0xF80u, 0xFFFFFFFDu);
    mem_w32(self + 0xF84u, 0xFFFFFFFBu);

    cpu->r[0] = self;
    return true;
}

/* 0x1006AC00: CExplosion::~CExplosion() */
bool decomp_explosion_dtor(Cpu *cpu) {
    mem_w32(cpu->r[0], VTBL_EXPLOSION);
    recomp_call(cpu, IMP_CBASE_DTOR);
    return true;
}

/* 0x1006ACE4: CExplosion::Update() */
bool decomp_explosion_update(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    if (mem_r8(self + 0xF70u) != 0) {
        return true;
    }

    int32_t frame = (int32_t)mem_r32(self + 0x918u) + 1;
    mem_w32(self + 0x918u, (uint32_t)frame);

    for (uint32_t r = 0; r < 3; r++) {
        uint32_t t_addr = self + 0xF7Cu + r * 4u;
        int32_t old_t = (int32_t)mem_r32(t_addr);
        int32_t new_t = old_t + 1;
        mem_w32(t_addr, (uint32_t)new_t);

        if (new_t > 0) {
            uint32_t verts = self + 0x004u + (r << 9);
            uint32_t vels = self + 0x604u + (r << 8);
            if ((uint32_t)old_t <= 2u) {
                for (uint32_t k = 0; k <= 0x1F; k += 2) {
                    uint32_t head = verts + (k + 1u) * 16u;
                    uint32_t vp = vels + (k >> 1) * 16u;
                    mem_w32(head + 0u, mem_r32(head + 0u) + mem_r32(vp + 0u));
                    mem_w32(head + 4u, mem_r32(head + 4u) + mem_r32(vp + 4u));
                    mem_w32(head + 8u, mem_r32(head + 8u) + mem_r32(vp + 8u));
                }
            } else if ((uint32_t)old_t <= 5u) {
                for (uint32_t k = 0; k <= 0x1F; k += 2) {
                    uint32_t tail = verts + k * 16u;
                    uint32_t head = tail + 16u;
                    uint32_t vp = vels + (k >> 1) * 16u;
                    uint32_t vx = mem_r32(vp + 0u);
                    uint32_t vy = mem_r32(vp + 4u);
                    uint32_t vz = mem_r32(vp + 8u);
                    mem_w32(tail + 0u, mem_r32(tail + 0u) + vx + vx);
                    mem_w32(tail + 4u, mem_r32(tail + 4u) + vy + vy);
                    mem_w32(tail + 8u, mem_r32(tail + 8u) + vz + vz);
                    mem_w32(head + 0u, mem_r32(head + 0u) + vx);
                    mem_w32(head + 4u, mem_r32(head + 4u) + vy);
                    mem_w32(head + 8u, mem_r32(head + 8u) + vz);
                }
            }
        }
    }

    if ((int32_t)mem_r32(self + 0x918u) > 0x20) {
        int32_t sc = (int32_t)mem_r32(self + 0xF74u);
        if (sc <= 0) {
            mem_w8(self + 0xF70u, 1);
        }
        mem_w32(self + 0xF74u, (uint32_t)(sc - 0x200));
    }

    for (uint32_t i = 0; i < 20; i++) {
        uint32_t cp = self + 0xCDCu + i * 16u;
        uint32_t vp = self + 0xE1Cu + i * 16u;
        mem_w32(cp + 0u, mem_r32(cp + 0u) + mem_r32(vp + 0u));
        mem_w32(cp + 4u, mem_r32(cp + 4u) + mem_r32(vp + 4u));
        mem_w32(cp + 8u, mem_r32(cp + 8u) + mem_r32(vp + 8u));
    }
    return true;
}

/* 0x1006AF14: CExplosion::Draw(CRenderer *rend) */
bool decomp_explosion_draw(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t rend = cpu->r[1];

    if (mem_r8(self + 0xF70u) != 0) {
        return true;
    }

    /* Guest scratch stack frame for matrices & prim descriptors */
    cpu->r[13] -= 0x1D0u;
    uint32_t sp = cpu->r[13];

    uint32_t line_idx   = sp + 0x004u; /* 2 ints */
    uint32_t mat_mul    = sp + 0x00Cu; /* 64B */
    uint32_t mat_unused = sp + 0x04Cu; /* 64B */
    uint32_t mat_spin   = sp + 0x08Cu; /* 64B */
    uint32_t mat_local  = sp + 0x0CCu; /* 64B */
    uint32_t prim_desc  = sp + 0x10Cu; /* 24B (also temp mtx before loop) */
    uint32_t idx3       = sp + 0x124u; /* 3 ints */
    uint32_t idx4       = sp + 0x130u; /* 4 ints */
    uint32_t mat_rot    = sp + 0x150u; /* 64B */
    uint32_t mat_world  = sp + 0x190u; /* 64B */

    write_identity_mtx(mat_world);
    write_zero_mtx(mat_rot);

    cpu->r[0] = mat_rot;
    cpu->r[1] = (uint32_t)(-(int32_t)mem_r32(self + 0x914u));
    recomp_call(cpu, FN_MTX_SET_ROTY);

    cpu->r[0] = mem_r32(self + 0xF78u);
    cpu->r[1] = mem_r32(self + 0x904u);
    recomp_call(cpu, FN_ARENA_CELL_MTX);
    uint32_t cell_mtx = cpu->r[0];

    cpu->r[0] = prim_desc; /* temporary 64B buffer matching original sp+0x10C */
    cpu->r[1] = mat_rot;
    cpu->r[2] = cell_mtx;
    recomp_call(cpu, FN_MTX_MUL_OUT);
    copy_words(mat_world, prim_desc, 16);

    cpu->r[0] = mem_r32(self + 0xF78u);
    cpu->r[1] = mat_world;
    cpu->r[2] = mem_r32(self + 0x90Cu);
    recomp_call(cpu, FN_ARENA_APPLY_CURVE);
    mem_w32(mat_world + 0x1Cu, mem_r32(self + 0x908u));

    mem_w32(rend + 0x1F8u, 0);

    mem_w32(idx3 + 0u, 0); mem_w32(idx3 + 4u, 1); mem_w32(idx3 + 8u, 2);
    mem_w32(idx4 + 0u, 0); mem_w32(idx4 + 4u, 1); mem_w32(idx4 + 8u, 2); mem_w32(idx4 + 12u, 0);

    write_identity_mtx(mat_local);
    write_zero_mtx(mat_spin);
    write_zero_mtx(mat_unused);

    cpu->r[0] = mat_unused;
    cpu->r[1] = mem_r32(self + 0x914u);
    recomp_call(cpu, FN_MTX_SET_ROTY);

    uint32_t spin = mem_r32(self + 0xF64u);
    if (!g_interp_subframe) {
        spin = (spin + 0xFAu) & 0xFFFu;
        mem_w32(self + 0xF64u, spin);
    }
    cpu->r[0] = mat_spin;
    cpu->r[1] = spin;
    recomp_call(cpu, FN_MTX_SET_ROTZ);

    for (uint32_t i = 0; i < 20; i++) {
        cpu->r[0] = mat_local;
        cpu->r[1] = mem_r32(self + 0xF74u);
        recomp_call(cpu, FN_MTX_SET_SCALE);

        cpu->r[0] = mat_mul;
        cpu->r[1] = mat_local;
        cpu->r[2] = mat_spin;
        recomp_call(cpu, FN_MTX_MUL_OUT);
        copy_words(mat_local, mat_mul, 16);

        uint32_t cp = self + 0xCDCu + i * 16u;
        mem_w32(mat_local + 0x0Cu, mem_r32(cp + 0u));
        mem_w32(mat_local + 0x1Cu, mem_r32(cp + 4u));
        mem_w32(mat_local + 0x2Cu, mem_r32(cp + 8u));

        cpu->r[0] = mat_mul;
        cpu->r[1] = mat_local;
        cpu->r[2] = mat_world;
        recomp_call(cpu, FN_MTX_MUL_OUT);
        copy_words(rend + 4u, mat_mul, 16);

        cpu->r[0] = rend;
        cpu->r[1] = 0;
        recomp_call(cpu, FN_REND_BEGIN_VERTS);

        cpu->r[0] = rend;
        cpu->r[1] = self + 0x91Cu + i * 48u;
        cpu->r[2] = 3;
        recomp_call(cpu, FN_REND_UPLOAD_VERTS);

        /* Filled triangle */
        mem_w8(rend + 0x218u, 1);
        mem_w32(prim_desc + 0x00u, 0x31u);
        mem_w32(prim_desc + 0x04u, 0);
        mem_w32(prim_desc + 0x08u, 3);
        mem_w32(prim_desc + 0x0Cu, idx3);
        mem_w32(prim_desc + 0x10u, 3);
        mem_w32(prim_desc + 0x14u, 0);
        mem_w32(rend + 0x1D8u, mem_r32(self + 0xF6Cu));
        mem_w32(rend + 0x1E0u, 1);
        cpu->r[0] = rend;
        cpu->r[1] = prim_desc;
        recomp_call(cpu, FN_REND_SUBMIT_PRIM);
        mem_w8(rend + 0x218u, 0);

        /* White wireframe outline */
        cpu->r[0] = rend;
        cpu->r[1] = 0x400u;
        recomp_call(cpu, FN_REND_SET_ZBIAS);
        mem_w32(prim_desc + 0x00u, 0x122u);
        mem_w32(prim_desc + 0x04u, 0);
        mem_w32(prim_desc + 0x08u, 3);
        mem_w32(prim_desc + 0x0Cu, idx4);
        mem_w32(prim_desc + 0x10u, 4);
        mem_w32(prim_desc + 0x14u, 0);
        mem_w32(rend + 0x1D8u, 0xFFFu);
        mem_w32(rend + 0x1E0u, 1);
        cpu->r[0] = rend;
        cpu->r[1] = prim_desc;
        recomp_call(cpu, FN_REND_SUBMIT_PRIM);

        cpu->r[0] = rend;
        recomp_call(cpu, FN_REND_FLUSH_STATE);
    }

    /* Spark streak lines */
    copy_words(rend + 4u, mat_world, 16);
    mem_w32(prim_desc + 0x00u, 0x121u);
    mem_w32(prim_desc + 0x04u, 0);
    mem_w32(prim_desc + 0x08u, 0x60u);
    mem_w32(prim_desc + 0x0Cu, line_idx);
    mem_w32(prim_desc + 0x10u, 2);
    mem_w32(prim_desc + 0x14u, 0);
    mem_w32(rend + 0x1D8u, 0xFFFu);
    mem_w32(rend + 0x1E0u, 1);
    cpu->r[0] = rend;
    cpu->r[1] = 0;
    recomp_call(cpu, FN_REND_BEGIN_VERTS);

    int32_t frame = (int32_t)mem_r32(self + 0x918u);
    if (frame <= 11) {
        int32_t max_ring = frame >> 2;
        for (int32_t r = 0; r <= 2; r++) {
            if (r <= max_ring) {
                cpu->r[0] = rend;
                cpu->r[1] = self + 0x004u + ((uint32_t)r << 9);
                cpu->r[2] = 0x20u;
                recomp_call(cpu, FN_REND_UPLOAD_VERTS);

                for (uint32_t k = 0; k <= 0x1Du; k += 2) {
                    mem_w32(line_idx + 0u, k);
                    mem_w32(line_idx + 4u, k + 1u);
                    cpu->r[0] = rend;
                    cpu->r[1] = prim_desc;
                    recomp_call(cpu, FN_REND_SUBMIT_PRIM);
                }

                cpu->r[0] = rend;
                recomp_call(cpu, FN_REND_FLUSH_STATE);
            }
        }
    }

    cpu->r[13] += 0x1D0u;
    return true;
}

/* =========================================================================
 * CSparkFX (0x1006B420..0x1006C173)
 * ========================================================================= */

/* 0x1006B420: CSparkFX::CSparkFX() */
bool decomp_sparkfx_ctor(Cpu *cpu) {
    uint32_t self = cpu->r[0];

    recomp_call(cpu, IMP_CBASE_CTOR);
    mem_w32(self, VTBL_SPARKFX);

    init_vec4_array(self + 0x004u, 18);
    init_vec4_array(self + 0x124u, 12);
    init_vec4_array(self + 0x1E4u, 6);
    init_vec4_array(self + 0x244u, 6);
    init_vec4_array(self + 0x2ACu, 1);
    mem_w32(self + 0x2C0u, 0);
    init_vec4_array(self + 0x2C8u, 1);
    write_zero_mtx(self + 0x2D8u);

    /* 4-sided pyramid (5 vertices -> 12 indexed vertices at +0x124) */
    static const int32_t pyr_pts[5][4] = {
        { -0x1000, 0x0000, -0x1000, 0x1000 },
        {  0x1000, 0x0000, -0x1000, 0x1000 },
        {  0x1000, 0x0000,  0x1000, 0x1000 },
        { -0x1000, 0x0000,  0x1000, 0x1000 },
        {  0x0000, 0x2000,  0x0000, 0x1000 },
    };
    static const int32_t pyr_idx[12] = { 0, 4, 1,  1, 4, 2,  2, 4, 3,  3, 4, 0 };
    for (uint32_t i = 0; i < 12; i++) {
        uint32_t dst = self + 0x124u + i * 16u;
        int p = pyr_idx[i];
        mem_w32(dst + 0u, (uint32_t)pyr_pts[p][0]);
        mem_w32(dst + 4u, (uint32_t)pyr_pts[p][1]);
        mem_w32(dst + 8u, (uint32_t)pyr_pts[p][2]);
        mem_w32(dst + 12u, (uint32_t)pyr_pts[p][3]);
    }

    /* 6-sided hexagonal pyramid (7 vertices -> 18 indexed vertices at +0x004) */
    static const int32_t hex_pts[7][4] = {
        { -0x1000, 0x0000, -2364, 0x1000 },
        { -0x1000, 0x0000,  2364, 0x1000 },
        {  0x0000, 0x0000, -4729, 0x1000 },
        {  0x0000, 0x0000,  4729, 0x1000 },
        {  0x1000, 0x0000, -2364, 0x1000 },
        {  0x1000, 0x0000,  2364, 0x1000 },
        {  0x0000, 0x2000,  0x0000, 0x1000 },
    };
    static const int32_t hex_idx[18] = {
        0, 1, 6,  1, 3, 6,  3, 5, 6,  5, 4, 6,  4, 2, 6,  2, 0, 6
    };
    for (uint32_t i = 0; i < 18; i++) {
        uint32_t dst = self + 0x004u + i * 16u;
        int p = hex_idx[i];
        mem_w32(dst + 0u, (uint32_t)hex_pts[p][0]);
        mem_w32(dst + 4u, (uint32_t)hex_pts[p][1]);
        mem_w32(dst + 8u, (uint32_t)hex_pts[p][2]);
        mem_w32(dst + 12u, (uint32_t)hex_pts[p][3]);
    }

    mem_w8(self + 0x2A4u, 0);
    mem_w8(self + 0x2A5u, 0);
    mem_w32(self + 0x2A8u, 0);

    cpu->r[0] = self + 0x1E4u;
    cpu->r[1] = 0x60u;
    recomp_call(cpu, IMP_MEM_FILLZ);
    cpu->r[0] = self + 0x244u;
    cpu->r[1] = 0x60u;
    recomp_call(cpu, IMP_MEM_FILLZ);

    init_vec4_array(self + 0x2ACu, 1);
    mem_w8(self + 0x2BCu, 1);
    mem_w32(self + 0x2C0u, 0x1000u);
    mem_w32(self + 0x2C4u, 0);
    init_vec4_array(self + 0x2C8u, 1);
    write_identity_mtx(self + 0x2D8u);

    /*
     * Compute centroids and velocities for 12 triangles (0..11) exactly as the
     * original binary does (note: entries 6..11 walk through +0x124 and write
     * sequentially into +0x1E4+i*16 / +0x244+i*16).
     */
    const int32_t inv3 = (int32_t)(0x40000000 / 0x3000);
    for (uint32_t t = 0; t < 12; t++) {
        uint32_t tri_base = self + 0x004u + t * 48u;
        int32_t sx = (int32_t)mem_r32(tri_base + 0u) + (int32_t)mem_r32(tri_base + 16u) + (int32_t)mem_r32(tri_base + 32u);
        int32_t sy = (int32_t)mem_r32(tri_base + 4u) + (int32_t)mem_r32(tri_base + 20u) + (int32_t)mem_r32(tri_base + 36u);
        int32_t sz = (int32_t)mem_r32(tri_base + 8u) + (int32_t)mem_r32(tri_base + 24u) + (int32_t)mem_r32(tri_base + 40u);

        int32_t cx = fp18_mul(sx, inv3);
        int32_t cy = fp18_mul(sy, inv3);
        int32_t cz = fp18_mul(sz, inv3);

        uint32_t cp = self + 0x1E4u + t * 16u;
        mem_w32(cp + 0u, (uint32_t)cx);
        mem_w32(cp + 4u, (uint32_t)cy);
        mem_w32(cp + 8u, (uint32_t)cz);
        mem_w32(cp + 12u, 0x1000u);

        for (uint32_t v = 0; v < 3; v++) {
            uint32_t vp = tri_base + v * 16u;
            mem_w32(vp + 0u, (uint32_t)((int32_t)mem_r32(vp + 0u) - cx));
            mem_w32(vp + 4u, (uint32_t)((int32_t)mem_r32(vp + 4u) - cy));
            mem_w32(vp + 8u, (uint32_t)((int32_t)mem_r32(vp + 8u) - cz));
        }

        uint32_t velp = self + 0x244u + t * 16u;
        mem_w32(velp + 0u, (uint32_t)fp12_mul((int32_t)mem_r32(cp + 0u), 0x200));
        mem_w32(velp + 4u, (uint32_t)fp12_mul((int32_t)mem_r32(cp + 4u) + 0x380, 0x200));
        mem_w32(velp + 8u, (uint32_t)fp12_mul((int32_t)mem_r32(cp + 8u) - 0xE00, 0x200));
    }

    cpu->r[0] = self;
    return true;
}

/* 0x1006BC7C: CSparkFX::~CSparkFX() */
bool decomp_sparkfx_dtor(Cpu *cpu) {
    mem_w32(cpu->r[0], VTBL_SPARKFX);
    recomp_call(cpu, IMP_CBASE_DTOR);
    return true;
}

/* 0x1006BD10: CSparkFX::Spawn(uint32_t arg1, TVec4 pos_by_val, uint32_t tileIdx) */
bool decomp_sparkfx_spawn(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t arg1 = cpu->r[1];
    uint32_t sp = cpu->r[13];

    mem_w32(sp + 0u, cpu->r[2]);
    mem_w32(sp + 4u, cpu->r[3]);
    mem_w32(self + 0x318u, mem_r32(sp + 0x10u));
    copy_words(self + 0x2C8u, sp, 4);
    mem_w32(self + 0x2C4u, arg1);
    mem_w8(self + 0x2A4u, 1);
    mem_w8(self + 0x2A5u, 1);
    mem_w32(self + 0x2A8u, 0);
    mem_w8(self + 0x2BCu, 0);
    mem_w32(self + 0x2C0u, 0x1000u);

    /* Callee pops 8 bytes of by-value struct spill space (original add sp, sp, #8) */
    cpu->r[13] += 8u;
    return true;
}

/* 0x1006BD74: CSparkFX::Update(CArena *arena) */
bool decomp_sparkfx_update(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t arena = cpu->r[1];

    if (mem_r8(self + 0x2A4u) == 0) {
        return true;
    }

    int32_t frame = (int32_t)mem_r32(self + 0x2A8u) + 1;
    mem_w32(self + 0x2A8u, (uint32_t)frame);
    if (frame > 0x1E) {
        uint32_t tile_idx = mem_r32(self + 0x318u);
        uint32_t tiles = mem_r32(arena + 0x28u);
        uint32_t cell = mem_r32(tiles + tile_idx * 4u);
        if ((cell & 0x0F000000u) == 0) {
            mem_w32(tiles + tile_idx * 4u, cell | 0x20000u);
            mem_w8(self + 0x2A4u, 0);
        }
        return true;
    }

    int32_t sc = (int32_t)mem_r32(self + 0x2C0u) - 0x200;
    mem_w32(self + 0x2C0u, (uint32_t)sc);
    if (sc < 0) {
        mem_w8(self + 0x2A5u, 0);
    }

    cpu->r[13] -= 0x110u;
    uint32_t sp = cpu->r[13];
    uint32_t cell_pos = sp + 0x00u; /* 16B */
    uint32_t mat_a    = sp + 0x10u; /* 64B */
    uint32_t mat_b    = sp + 0x50u; /* 64B */
    uint32_t mat_c    = sp + 0x90u; /* 64B */
    uint32_t mat_zero = sp + 0xD0u; /* 64B */

    write_zero_mtx(mat_zero);
    write_identity_mtx(mat_c);
    write_identity_mtx(mat_b);
    write_identity_mtx(mat_a);
    init_vec4_array(cell_pos, 1);

    cpu->r[0] = arena;
    cpu->r[1] = cell_pos;
    cpu->r[2] = self + 0x2C8u;
    recomp_call(cpu, FN_ARENA_CELL_POS);

    cpu->r[0] = arena;
    cpu->r[1] = mat_b;
    cpu->r[2] = mem_r32(cell_pos + 8u);
    recomp_call(cpu, FN_ARENA_APPLY_CURVE);

    cpu->r[0] = arena;
    cpu->r[1] = mem_r32(cell_pos + 0u);
    recomp_call(cpu, FN_ARENA_CELL_MTX);
    uint32_t cmtx = cpu->r[0];

    cpu->r[0] = mat_a;
    cpu->r[1] = mat_zero;
    cpu->r[2] = cmtx;
    recomp_call(cpu, FN_MTX_MUL_ASSIGN);

    cpu->r[0] = self + 0x2D8u;
    cpu->r[1] = mat_a;
    cpu->r[2] = mat_b;
    recomp_call(cpu, FN_MTX_MUL_ASSIGN);

    cpu->r[0] = arena;
    cpu->r[1] = mem_r32(cell_pos + 0u);
    recomp_call(cpu, FN_ARENA_CELL_MTX);
    cmtx = cpu->r[0];

    cpu->r[0] = self + 0x2D8u;
    cpu->r[1] = cmtx;
    cpu->r[2] = mat_b;
    recomp_call(cpu, FN_MTX_MUL_ASSIGN);

    for (uint32_t i = 0; i < 12; i++) {
        uint32_t cp = self + 0x1E4u + i * 16u;
        uint32_t vp = self + 0x244u + i * 16u;
        mem_w32(cp + 0u, mem_r32(cp + 0u) + mem_r32(vp + 0u));
        mem_w32(cp + 4u, mem_r32(cp + 4u) + mem_r32(vp + 4u));
        mem_w32(cp + 8u, mem_r32(cp + 8u) + mem_r32(vp + 8u));
    }

    cpu->r[13] += 0x110u;
    return true;
}

/* 0x1006C004: CSparkFX::Draw(CRenderer *rend) */
bool decomp_sparkfx_draw(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t rend = cpu->r[1];

    if (mem_r8(self + 0x2A4u) == 0 || mem_r8(self + 0x2A5u) == 0) {
        return true;
    }

    cpu->r[13] -= 0x64u;
    uint32_t sp = cpu->r[13];
    uint32_t mat_local = sp + 0x00u; /* 64B */
    uint32_t prim_desc = sp + 0x40u; /* 24B */
    uint32_t idx3      = sp + 0x58u; /* 12B */

    mem_w32(rend + 0x1D8u, 0x0F0Fu);
    mem_w32(rend + 0x1E0u, 1);
    mem_w32(idx3 + 0u, 0);
    mem_w32(idx3 + 4u, 1);
    mem_w32(idx3 + 8u, 2);

    write_identity_mtx(mat_local);
    cpu->r[0] = mat_local;
    cpu->r[1] = mem_r32(self + 0x2C0u);
    recomp_call(cpu, FN_MTX_SET_SCALE);

    for (uint32_t i = 0; i < 6; i++) {
        cpu->r[0] = mat_local;
        cpu->r[1] = self + 0x1E4u + i * 16u;
        recomp_call(cpu, FN_MTX_SET_TRANS);

        cpu->r[0] = rend + 4u;
        cpu->r[1] = mat_local;
        cpu->r[2] = self + 0x2D8u;
        recomp_call(cpu, FN_MTX_MUL_ASSIGN);

        cpu->r[0] = rend;
        cpu->r[1] = 0;
        recomp_call(cpu, FN_REND_BEGIN_VERTS);

        cpu->r[0] = rend;
        cpu->r[1] = self + 0x004u + i * 48u;
        cpu->r[2] = 3;
        recomp_call(cpu, FN_REND_UPLOAD_VERTS);

        mem_w8(rend + 0x218u, 1);
        mem_w32(prim_desc + 0x00u, 0x31u);
        mem_w32(prim_desc + 0x04u, 0);
        mem_w32(prim_desc + 0x08u, 3);
        mem_w32(prim_desc + 0x0Cu, idx3);
        mem_w32(prim_desc + 0x10u, 3);
        mem_w32(prim_desc + 0x14u, 0);
        cpu->r[0] = rend;
        cpu->r[1] = prim_desc;
        recomp_call(cpu, FN_REND_SUBMIT_PRIM);

        cpu->r[0] = rend;
        recomp_call(cpu, FN_REND_FLUSH_STATE);
    }

    cpu->r[13] += 0x64u;
    return true;
}
