#ifndef SNAKES_CPU_H
#define SNAKES_CPU_H

#include <stdint.h>
#include <stdbool.h>
#include <setjmp.h>
#include "mem.h"

typedef struct TrapFrame {
    jmp_buf env;
    uint32_t guest_trap_addr;   // TTrap* in guest stack
    uint32_t guest_result_addr; // TInt* aResult in guest stack
    uint32_t saved_r[16];
    int cleanup_depth;
    int leave_code;
} TrapFrame;

#define MAX_TRAP_DEPTH 64
#define MAX_CLEANUP_ITEMS 256

typedef struct CleanupItem {
    uint32_t func; // 0 = CBase* (virtual dtor), 1 = User::Free(void*), else TCleanupOperation fn(ptr)
    uint32_t ptr;
} CleanupItem;

typedef struct Cpu {
    uint32_t r[16];
    uint8_t N, Z, C, V;
    uint64_t calls;

    TrapFrame traps[MAX_TRAP_DEPTH];
    int trap_depth;

    CleanupItem cleanup[MAX_CLEANUP_ITEMS];
    int cleanup_depth;
} Cpu;

/* Runtime dispatch & HLE hooks */
void recomp_call(Cpu *cpu, uint32_t addr);
void hle_dispatch(Cpu *cpu, int iat_idx);
TrapFrame *hle_trap_push(Cpu *cpu, uint32_t trap_addr, uint32_t result_addr);
void hle_trap_caught(Cpu *cpu, TrapFrame *tf);
void hle_trap_pop(Cpu *cpu);
void hle_leave(Cpu *cpu, int code);

static inline uint32_t arm_ror32(uint32_t val, uint32_t amt) {
    amt &= 31u;
    if (amt == 0) return val;
    return (val >> amt) | (val << (32u - amt));
}

static inline bool arm_cond(const Cpu *cpu, uint32_t cond) {
    switch (cond) {
        case 0x0: return cpu->Z != 0;                                // EQ
        case 0x1: return cpu->Z == 0;                                // NE
        case 0x2: return cpu->C != 0;                                // CS/HS
        case 0x3: return cpu->C == 0;                                // CC/LO
        case 0x4: return cpu->N != 0;                                // MI
        case 0x5: return cpu->N == 0;                                // PL
        case 0x6: return cpu->V != 0;                                // VS
        case 0x7: return cpu->V == 0;                                // VC
        case 0x8: return (cpu->C != 0) && (cpu->Z == 0);             // HI
        case 0x9: return (cpu->C == 0) || (cpu->Z != 0);             // LS
        case 0xA: return cpu->N == cpu->V;                           // GE
        case 0xB: return cpu->N != cpu->V;                           // LT
        case 0xC: return (cpu->Z == 0) && (cpu->N == cpu->V);        // GT
        case 0xD: return (cpu->Z != 0) || (cpu->N != cpu->V);        // LE
        case 0xE: return true;                                       // AL
        default:  return false;
    }
}

/* Barrel shifter with carry out (shift_type: 0=LSL, 1=LSR, 2=ASR, 3=ROR) */
static inline uint32_t arm_shift_imm(uint32_t val, uint32_t type, uint32_t amt, uint8_t c_in, uint8_t *c_out) {
    switch (type) {
        case 0: /* LSL */
            if (amt == 0) { *c_out = c_in; return val; }
            *c_out = (uint8_t)((val >> (32u - amt)) & 1u);
            return val << amt;
        case 1: /* LSR */
            if (amt == 0) { *c_out = (uint8_t)((val >> 31) & 1u); return 0; }
            *c_out = (uint8_t)((val >> (amt - 1u)) & 1u);
            return val >> amt;
        case 2: /* ASR */
            if (amt == 0) {
                *c_out = (uint8_t)((val >> 31) & 1u);
                return (val & 0x80000000u) ? 0xFFFFFFFFu : 0u;
            }
            *c_out = (uint8_t)((val >> (amt - 1u)) & 1u);
            return (uint32_t)((int32_t)val >> amt);
        case 3: /* ROR / RRX */
            if (amt == 0) { /* RRX */
                *c_out = (uint8_t)(val & 1u);
                return ((uint32_t)c_in << 31) | (val >> 1);
            }
            *c_out = (uint8_t)((val >> (amt - 1u)) & 1u);
            return (val >> amt) | (val << (32u - amt));
    }
    *c_out = c_in;
    return val;
}

static inline uint32_t arm_shift_reg(uint32_t val, uint32_t type, uint32_t amt, uint8_t c_in, uint8_t *c_out) {
    amt &= 0xFFu;
    if (amt == 0) { *c_out = c_in; return val; }
    switch (type) {
        case 0: /* LSL */
            if (amt < 32u) { *c_out = (uint8_t)((val >> (32u - amt)) & 1u); return val << amt; }
            if (amt == 32u) { *c_out = (uint8_t)(val & 1u); return 0; }
            *c_out = 0; return 0;
        case 1: /* LSR */
            if (amt < 32u) { *c_out = (uint8_t)((val >> (amt - 1u)) & 1u); return val >> amt; }
            if (amt == 32u) { *c_out = (uint8_t)((val >> 31) & 1u); return 0; }
            *c_out = 0; return 0;
        case 2: /* ASR */
            if (amt < 32u) { *c_out = (uint8_t)((val >> (amt - 1u)) & 1u); return (uint32_t)((int32_t)val >> amt); }
            *c_out = (uint8_t)((val >> 31) & 1u);
            return (val & 0x80000000u) ? 0xFFFFFFFFu : 0u;
        case 3: /* ROR */
            amt &= 31u;
            if (amt == 0) { *c_out = (uint8_t)((val >> 31) & 1u); return val; }
            *c_out = (uint8_t)((val >> (amt - 1u)) & 1u);
            return (val >> amt) | (val << (32u - amt));
    }
    *c_out = c_in;
    return val;
}

static inline void arm_set_nz(Cpu *cpu, uint32_t res) {
    cpu->N = (uint8_t)((res >> 31) & 1u);
    cpu->Z = (uint8_t)(res == 0);
}

static inline void arm_set_nzc(Cpu *cpu, uint32_t res, uint8_t c) {
    cpu->N = (uint8_t)((res >> 31) & 1u);
    cpu->Z = (uint8_t)(res == 0);
    cpu->C = c;
}

static inline uint32_t arm_add_s(Cpu *cpu, uint32_t a, uint32_t b, uint32_t cin) {
    uint64_t r64 = (uint64_t)a + (uint64_t)b + (uint64_t)cin;
    uint32_t res = (uint32_t)r64;
    cpu->N = (uint8_t)((res >> 31) & 1u);
    cpu->Z = (uint8_t)(res == 0);
    cpu->C = (uint8_t)(r64 >> 32);
    cpu->V = (uint8_t)((~(a ^ b) & (a ^ res)) >> 31);
    return res;
}

static inline uint32_t arm_sub_s(Cpu *cpu, uint32_t a, uint32_t b, uint32_t cin) {
    /* ARM SUB/SBC: a + ~b + cin (where SUB has cin=1, SBC has cin=cpu->C) */
    uint64_t r64 = (uint64_t)a + (uint64_t)(~b) + (uint64_t)cin;
    uint32_t res = (uint32_t)r64;
    cpu->N = (uint8_t)((res >> 31) & 1u);
    cpu->Z = (uint8_t)(res == 0);
    cpu->C = (uint8_t)(r64 >> 32);
    cpu->V = (uint8_t)(((a ^ b) & (a ^ res)) >> 31);
    return res;
}

#endif /* SNAKES_CPU_H */
