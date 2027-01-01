#ifndef SNAKES_DECOMP_PLATFORM_STUBS_H
#define SNAKES_DECOMP_PLATFORM_STUBS_H

#include <stdbool.h>
#include "../runtime/cpu.h"

/* Symbian DLL entry point */
bool decomp_e32dll_entry(Cpu *cpu);                 /* 0x10000000 */

/* N-Gage Arena Online lifecycle (used by CgameEngine boot & shutdown) */
bool decomp_arena_online_create(Cpu *cpu);          /* 0x10000C38 */
bool decomp_arena_online_destroy(Cpu *cpu);         /* 0x10000C5C */
bool decomp_arena_online_dtor(Cpu *cpu);            /* 0x10001194 */
bool decomp_arena_online_disconnect(Cpu *cpu);      /* 0x100015A4 */
bool decomp_arena_online_get_user(Cpu *cpu);        /* 0x10001F24 */
bool decomp_arena_online_set_user(Cpu *cpu);        /* 0x10001FD0 */

/* Unreachable N-Gage platform-only subsystem stubs (Arena Online, BT OBEX/SDP, SIS builder, dead helpers) */
bool decomp_stub_dead_split(Cpu *cpu);              /* 0x1002D31C, 0x1002D3D0 */
bool decomp_stub_arena_online(Cpu *cpu);            /* N-Gage Arena TCP/HTTP client */
bool decomp_stub_bt_obex(Cpu *cpu);                 /* Symbian Bluetooth OBEX/SDP/SIS */
bool decomp_stub_bitgdi_dead(Cpu *cpu);             /* Unreferenced BitGDI offscreen boilerplate */

#endif /* SNAKES_DECOMP_PLATFORM_STUBS_H */
