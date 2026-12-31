#ifndef SNAKES_MEM_H
#define SNAKES_MEM_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GUEST_CODE_BASE  0x10000000u
#define GUEST_CODE_MAX   0x00100000u /* 1 MB code window */

#define GUEST_RAM_BASE   0x20000000u
#define GUEST_RAM_SIZE   (32u * 1024u * 1024u) /* 32 MB guest RAM */
#define GUEST_STATIC_BASE 0x20000000u
#define GUEST_HEAP_BASE   0x20100000u
#define GUEST_HEAP_END    0x21E00000u
#define GUEST_STACK_TOP   0x21FF0000u

#define HLE_THUNK_BASE   0xF0000000u
#define HLE_THUNK_END    0xF1000000u

extern uint8_t *g_code_mem;
extern uint32_t g_code_size;
extern uint8_t *g_ram_mem;

bool mem_init(const char *app_path);
void mem_shutdown(void);

/* Guest heap allocator (inside 0x20100000..0x21E00000) */
uint32_t guest_alloc(uint32_t size);
uint32_t guest_alloc_zero(uint32_t size);
uint32_t guest_realloc(uint32_t addr, uint32_t new_size);
void     guest_free(uint32_t addr);
uint32_t guest_static_alloc(uint32_t size); /* bump allocator in 0x20000000..0x200FFFFF */

#ifdef __ANDROID__
#include <android/log.h>
#define SNAKES_FATAL(...) do { \
    __android_log_print(ANDROID_LOG_ERROR, "Snakes", __VA_ARGS__); \
    fprintf(stderr, __VA_ARGS__); \
} while (0)
#else
#define SNAKES_FATAL(...) fprintf(stderr, __VA_ARGS__)
#endif

/* Bounds-checked pointer translation */
static inline uint8_t *mem_ptr(uint32_t addr) {
    if (addr >= GUEST_RAM_BASE && addr < GUEST_RAM_BASE + GUEST_RAM_SIZE) {
        return g_ram_mem + (addr - GUEST_RAM_BASE);
    }
    if (addr >= GUEST_CODE_BASE && addr < GUEST_CODE_BASE + g_code_size) {
        return g_code_mem + (addr - GUEST_CODE_BASE);
    }
    SNAKES_FATAL("[MEM FATAL] invalid guest address 0x%08X\n", addr);
    abort();
}

static inline bool mem_valid(uint32_t addr) {
    if (addr >= GUEST_RAM_BASE && addr < GUEST_RAM_BASE + GUEST_RAM_SIZE) return true;
    if (addr >= GUEST_CODE_BASE && addr < GUEST_CODE_BASE + g_code_size) return true;
    return false;
}

static inline uint8_t mem_r8(uint32_t addr) {
    return *mem_ptr(addr);
}

static inline uint16_t mem_r16(uint32_t addr) {
    uint16_t v;
    memcpy(&v, mem_ptr(addr), 2);
    return v;
}

static inline uint32_t mem_r32(uint32_t addr) {
    uint32_t v;
    memcpy(&v, mem_ptr(addr), 4);
    return v;
}

/* ARMv4 unaligned LDR rotates right by (addr & 3) * 8 */
static inline uint32_t mem_r32_arm(uint32_t addr) {
    uint32_t v;
    memcpy(&v, mem_ptr(addr & ~3u), 4);
    uint32_t rot = (addr & 3u) * 8u;
#if defined(__GNUC__) || defined(__clang__)
    if (__builtin_expect(rot != 0, 0)) {
#else
    if (rot != 0) {
#endif
        v = (v >> rot) | (v << (32u - rot));
    }
    return v;
}

static inline void mem_w8(uint32_t addr, uint8_t v) {
    if (addr < GUEST_RAM_BASE || addr >= GUEST_RAM_BASE + GUEST_RAM_SIZE) {
        SNAKES_FATAL("[MEM FATAL] write8 to non-RAM 0x%08X (val=0x%02X)\n", addr, v);
        abort();
    }
    g_ram_mem[addr - GUEST_RAM_BASE] = v;
}

static inline void mem_w16(uint32_t addr, uint16_t v) {
    if (addr < GUEST_RAM_BASE || addr + 2 > GUEST_RAM_BASE + GUEST_RAM_SIZE) {
        SNAKES_FATAL("[MEM FATAL] write16 to non-RAM 0x%08X\n", addr);
        abort();
    }
    memcpy(g_ram_mem + (addr - GUEST_RAM_BASE), &v, 2);
}

static inline void mem_w32(uint32_t addr, uint32_t v) {
    if (addr < GUEST_RAM_BASE || addr + 4 > GUEST_RAM_BASE + GUEST_RAM_SIZE) {
        SNAKES_FATAL("[MEM FATAL] write32 to non-RAM 0x%08X (val=0x%08X)\n", addr, v);
        abort();
    }
    memcpy(g_ram_mem + (addr - GUEST_RAM_BASE), &v, 4);
}

#endif /* SNAKES_MEM_H */
