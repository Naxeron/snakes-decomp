/*
 * Clean-room C implementations of the minimal N-Gage Arena Online lifecycle
 * required by CgameEngine boot/shutdown, plus explicit safe stubs for
 * N-Gage platform-only networking/Bluetooth/OBEX/SIS/BitGDI subsystems that
 * do not exist on native desktop Linux.
 */
#include "platform_stubs.h"
#include "../runtime/mem.h"
#include <stdio.h>

extern void recomp_call(Cpu *cpu, uint32_t addr);

#define IMP_CBASE_NEWL       0x1009317Cu
#define IMP_CBASE_DTOR       0x10092D6Cu

#define VTABLE_ARENA_MAIN    0x1009C0F0u
#define VTABLE_ARENA_IFACE04 0x1009C158u
#define VTABLE_ARENA_IFACE08 0x1009C108u
#define VTABLE_ARENA_IFACE0C 0x1009C21Cu

/* 0x10000000: E32Dll(TDllReason) */
bool decomp_e32dll_entry(Cpu *cpu) {
    cpu->r[0] = 0u;
    return true;
}

/* 0x10000C38: CArenaOnline::NewInterfaceL(MArenaObserver*)
 * Allocates zero-filled 0x2404-byte guest object with real MI vtables and
 * returns the interface sub-object pointer (obj + 8), matching original ABI. */
bool decomp_arena_online_create(Cpu *cpu) {
    uint32_t observer = cpu->r[0];

    cpu->r[0] = 0x2404u;
    recomp_call(cpu, IMP_CBASE_NEWL);
    uint32_t obj = cpu->r[0];
    if (obj != 0) {
        mem_w32(obj + 0x00u, VTABLE_ARENA_MAIN);
        mem_w32(obj + 0x04u, VTABLE_ARENA_IFACE04);
        mem_w32(obj + 0x08u, VTABLE_ARENA_IFACE08);
        mem_w32(obj + 0x0Cu, VTABLE_ARENA_IFACE0C);
        mem_w32(obj + 0x294u, 2u);
        mem_w32(obj + 0x2400u, observer);
        cpu->r[0] = obj + 8u;
    } else {
        cpu->r[0] = 0u;
    }
    return true;
}

/* 0x10000C5C: CArenaOnline::DeleteInterface(MArenaOnline*) */
bool decomp_arena_online_destroy(Cpu *cpu) {
    uint32_t iface = cpu->r[0];
    if (iface == 0) return true;
    uint32_t obj = iface - 8u;
    uint32_t vtbl = mem_r32(obj);
    uint32_t dtor = mem_r32(vtbl + 0x14u);
    cpu->r[0] = obj;
    cpu->r[1] = 3u;
    recomp_call(cpu, dtor);
    return true;
}

/* 0x10001194: CArenaOnline::~CArenaOnline(int flags) */
bool decomp_arena_online_dtor(Cpu *cpu) {
    recomp_call(cpu, IMP_CBASE_DTOR);
    return true;
}

/* 0x100015A4: CArenaOnline::Disconnect() */
bool decomp_arena_online_disconnect(Cpu *cpu) {
    cpu->r[0] = 0u;
    return true;
}

static void guest_strcpy_n(uint32_t dst, uint32_t src, uint32_t max_bytes) {
    if (dst == 0 || src == 0 || max_bytes == 0) return;
    uint32_t i = 0;
    while (i + 1u < max_bytes) {
        uint8_t ch = mem_r8(src + i);
        mem_w8(dst + i, ch);
        if (ch == 0) return;
        i++;
    }
    mem_w8(dst + i, 0);
}

/* 0x10001F24: CArenaOnline::GetCredentials(SArCreds *dst) */
bool decomp_arena_online_get_user(Cpu *cpu) {
    uint32_t obj = cpu->r[0];
    uint32_t dst = cpu->r[1];
    if (obj != 0 && dst != 0) {
        guest_strcpy_n(dst + 0x00u, obj + 0x2A0u, 0x40u);
        guest_strcpy_n(dst + 0x40u, obj + 0x2FCu, 0x40u);
        guest_strcpy_n(dst + 0x80u, obj + 0x2FCu, 0x40u);
    }
    return true;
}

/* 0x10001FD0: CArenaOnline::SetCredentials(const SArCreds *src) */
bool decomp_arena_online_set_user(Cpu *cpu) {
    uint32_t obj = cpu->r[0];
    uint32_t src = cpu->r[1];
    if (obj != 0 && src != 0) {
        guest_strcpy_n(obj + 0x2A0u, src + 0x00u, 0x40u);
        guest_strcpy_n(obj + 0x2ECu, src + 0x00u, 0x10u);
        guest_strcpy_n(obj + 0x2FCu, src + 0x40u, 0x40u);
    }
    return true;
}

/* Dead inline-asm split labels of already-decompiled 0x1002D12C */
bool decomp_stub_dead_split(Cpu *cpu) {
    (void)cpu;
    return true;
}

/* Unreachable N-Gage Arena Online TCP/HTTP networking methods */
bool decomp_stub_arena_online(Cpu *cpu) {
    static bool s_warned = false;
    if (!s_warned) {
        fprintf(stderr, "[PLATFORM] N-Gage Arena Online networking is unavailable on desktop (lr=0x%08X)\n", cpu->r[14]);
        s_warned = true;
    }
    cpu->r[0] = 0u;
    return true;
}

/* Unreachable Symbian Bluetooth OBEX/SDP/SIS beaming & BT multiplayer methods */
bool decomp_stub_bt_obex(Cpu *cpu) {
    static bool s_warned = false;
    if (!s_warned) {
        fprintf(stderr, "[PLATFORM] Symbian Bluetooth/OBEX/SIS subsystem is unavailable on desktop (lr=0x%08X)\n", cpu->r[14]);
        s_warned = true;
    }
    cpu->r[0] = 0u;
    return true;
}

/* Unreferenced Symbian BitGDI offscreen helper boilerplate */
bool decomp_stub_bitgdi_dead(Cpu *cpu) {
    cpu->r[0] = 0u;
    return true;
}
