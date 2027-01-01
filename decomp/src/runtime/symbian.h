#ifndef SNAKES_SYMBIAN_H
#define SNAKES_SYMBIAN_H

#include <stdint.h>
#include <stdbool.h>
#include "mem.h"
#include "cpu.h"

/* Symbian TDesType (top 4 bits of TDesC::iLength) */
enum {
    DES_BUFC     = 0, /* TBufCBase / HBufC: [len|0<<28][data...] */
    DES_PTRC     = 1, /* TPtrC:             [len|1<<28][ptr] */
    DES_PTR      = 2, /* TPtr:              [len|2<<28][maxlen][ptr] */
    DES_BUF      = 3, /* TBufBase:          [len|3<<28][maxlen][data...] */
    DES_BUFC_PTR = 4, /* TPtr to TBufC/HBufC: [len|4<<28][maxlen][ptr_to_TBufCBase] */
};

#define DES_LEN_MASK 0x0FFFFFFFu

/* Symbian TDisplayMode */
enum {
    EDisplayNone = 0,
    EGray2 = 1,
    EGray4 = 2,
    EGray16 = 3,
    EGray256 = 4,
    EColor16 = 5,
    EColor256 = 6,
    EColor64K = 7,
    EColor16M = 8,
    ERgb = 9,
    EColor4K = 10,
};

/* Symbian error codes */
enum {
    KErrNone = 0,
    KErrNotFound = -1,
    KErrGeneral = -2,
    KErrCancel = -3,
    KErrNoMemory = -4,
    KErrNotSupported = -5,
    KErrArgument = -6,
    KErrTotalLossOfPrecision = -7,
    KErrBadHandle = -8,
    KErrOverflow = -9,
    KErrUnderflow = -10,
    KErrAlreadyExists = -11,
    KErrPathNotFound = -12,
    KErrDied = -13,
    KErrInUse = -14,
    KErrServerTerminated = -15,
    KErrServerBusy = -16,
    KErrCompletion = -17,
    KErrNotReady = -18,
    KErrUnknown = -19,
    KErrCorrupt = -20,
    KErrAccessDenied = -21,
    KErrLocked = -22,
    KErrWrite = -23,
    KErrDisMounted = -24,
    KErrEof = -25,
    KRequestPending = -0x7FFFFFFF - 1 /* 0x80000000 -> actually KRequestPending = -2147483647 = 0x80000001 */
};
#define K_REQUEST_PENDING ((uint32_t)0x80000001u)

/* Descriptor helpers (8-bit and 16-bit share identical header layout!) */
static inline uint32_t des_type(uint32_t des_addr) {
    return mem_r32(des_addr) >> 28;
}

static inline uint32_t des_len(uint32_t des_addr) {
    return mem_r32(des_addr) & DES_LEN_MASK;
}

static inline uint32_t des_maxlen(uint32_t des_addr) {
    uint32_t t = des_type(des_addr);
    if (t == DES_PTR || t == DES_BUF || t == DES_BUFC_PTR) {
        return mem_r32(des_addr + 4);
    }
    return des_len(des_addr);
}

static inline uint32_t des_data_addr(uint32_t des_addr) {
    uint32_t t = des_type(des_addr);
    switch (t) {
        case DES_BUFC:     return des_addr + 4;
        case DES_PTRC:     return mem_r32(des_addr + 4);
        case DES_PTR:      return mem_r32(des_addr + 8);
        case DES_BUF:      return des_addr + 8;
        case DES_BUFC_PTR: return mem_r32(des_addr + 8) + 4;
        default:
            fprintf(stderr, "[DES FATAL] bad descriptor type %u at 0x%08X (hdr=0x%08X)\n",
                    t, des_addr, mem_r32(des_addr));
            abort();
    }
}

static inline void des_set_len(uint32_t des_addr, uint32_t new_len) {
    uint32_t t = des_type(des_addr);
    mem_w32(des_addr, (t << 28) | (new_len & DES_LEN_MASK));
    if (t == DES_BUFC_PTR) {
        uint32_t bufc = mem_r32(des_addr + 8);
        uint32_t bt = mem_r32(bufc) >> 28;
        mem_w32(bufc, (bt << 28) | (new_len & DES_LEN_MASK));
    }
}

static inline void des16_to_cstr(uint32_t des_addr, char *out, size_t out_sz) {
    uint32_t len = des_len(des_addr);
    uint32_t data = des_data_addr(des_addr);
    size_t n = len < (out_sz - 1) ? len : (out_sz - 1);
    for (size_t i = 0; i < n; i++) {
        uint16_t ch = mem_r16(data + (uint32_t)(i * 2));
        out[i] = (ch < 128) ? (char)ch : '?';
    }
    out[n] = '\0';
}

static inline void des8_to_cstr(uint32_t des_addr, char *out, size_t out_sz) {
    uint32_t len = des_len(des_addr);
    uint32_t data = des_data_addr(des_addr);
    size_t n = len < (out_sz - 1) ? len : (out_sz - 1);
    if (n > 0) memcpy(out, mem_ptr(data), n);
    out[n] = '\0';
}

static inline void des16_copy_cstr(uint32_t des_addr, const char *s) {
    uint32_t maxl = des_maxlen(des_addr);
    uint32_t data = des_data_addr(des_addr);
    uint32_t n = (uint32_t)strlen(s);
    if (n > maxl) n = maxl;
    for (uint32_t i = 0; i < n; i++) {
        mem_w16(data + i * 2, (uint16_t)(uint8_t)s[i]);
    }
    des_set_len(des_addr, n);
}

static inline void des8_copy_bytes(uint32_t des_addr, const void *src, uint32_t len) {
    uint32_t maxl = des_maxlen(des_addr);
    uint32_t data = des_data_addr(des_addr);
    if (len > maxl) len = maxl;
    if (len > 0) memcpy(mem_ptr(data), src, len);
    des_set_len(des_addr, len);
}

/* Allocate HBufC16 in guest heap from UTF-16LE buffer */
static inline uint32_t hbufc16_new_u16(const uint16_t *u16, uint32_t len) {
    uint32_t p = guest_alloc(4 + len * 2 + 2);
    mem_w32(p, (DES_BUFC << 28) | (len & DES_LEN_MASK));
    if (len) memcpy(mem_ptr(p + 4), u16, len * 2);
    mem_w16(p + 4 + len * 2, 0);
    return p;
}

static inline uint32_t hbufc16_new_cstr(const char *s) {
    uint32_t len = (uint32_t)strlen(s);
    uint32_t p = guest_alloc(4 + len * 2 + 2);
    mem_w32(p, (DES_BUFC << 28) | (len & DES_LEN_MASK));
    for (uint32_t i = 0; i < len; i++) mem_w16(p + 4 + i * 2, (uint16_t)(uint8_t)s[i]);
    mem_w16(p + 4 + len * 2, 0);
    return p;
}

static inline uint32_t hbufc8_new_bytes(const void *src, uint32_t len) {
    uint32_t p = guest_alloc(4 + len + 1);
    mem_w32(p, (DES_BUFC << 28) | (len & DES_LEN_MASK));
    if (len && src) memcpy(mem_ptr(p + 4), src, len);
    mem_w8(p + 4 + len, 0);
    return p;
}

/* Dynamic HLE thunk registration (for host-created C++ vtables) */
typedef void (*HleThunkFn)(Cpu *cpu, void *ctx);
uint32_t hle_register_thunk(const char *name, HleThunkFn fn, void *ctx);

/* Guest C++ helper: call a guest function / virtual method from host C */
static inline uint32_t guest_call(Cpu *cpu, uint32_t addr, uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    uint32_t saved_r[16];
    uint8_t sN = cpu->N, sZ = cpu->Z, sC = cpu->C, sV = cpu->V;
    memcpy(saved_r, cpu->r, sizeof(saved_r));
    cpu->r[0] = a0;
    cpu->r[1] = a1;
    cpu->r[2] = a2;
    cpu->r[3] = a3;
    cpu->r[14] = 0xFFFFFFFEu; /* sentinel return address */
    recomp_call(cpu, addr);
    uint32_t ret = cpu->r[0];
    memcpy(cpu->r, saved_r, sizeof(saved_r));
    cpu->N = sN; cpu->Z = sZ; cpu->C = sC; cpu->V = sV;
    return ret;
}

/* Virtual call through guest object's vtable at slot byte offset `voff` */
static inline uint32_t guest_vcall(Cpu *cpu, uint32_t obj, uint32_t voff, uint32_t a1, uint32_t a2, uint32_t a3) {
    uint32_t vtbl = mem_r32(obj);
    uint32_t fn = mem_r32(vtbl + voff);
    return guest_call(cpu, fn, obj, a1, a2, a3);
}

#endif /* SNAKES_SYMBIAN_H */
