/*
 * Clean-room C decompilation of Snakes (6r45_1.app) runtime inline getters,
 * setters, container helpers, destructors, debug print no-ops, and C++
 * multiple-inheritance this-adjustment thunks (0x100948DC..0x100954F0 +
 * 0x1003B554..0x1003BE24).
 */
#include "runtime_thunks.h"
#include "../runtime/mem.h"

extern void recomp_call(Cpu *cpu, uint32_t addr);

/* ================= Generic No-ops & Constant Returns ================= */
bool decomp_noop(Cpu *cpu)     { (void)cpu; return true; }
bool decomp_ret_zero(Cpu *cpu) { cpu->r[0] = 0; return true; }
bool decomp_ret_one(Cpu *cpu)  { cpu->r[0] = 1; return true; }

/* ================= Symbian Resource Close & Small Helpers ================= */
bool decomp_thunk_rreadstream_release(Cpu *cpu) { recomp_call(cpu, 0x10093B2Cu); return true; }
bool decomp_thunk_rwritestream_close(Cpu *cpu)  { recomp_call(cpu, 0x10093B0Cu); return true; }
bool decomp_thunk_cinstfile_close(Cpu *cpu)     { recomp_call(cpu, 0x100947FCu); return true; }
bool decomp_thunk_rhandle_close(Cpu *cpu)       { recomp_call(cpu, 0x10092E7Cu); return true; }
bool decomp_thunk_rfsbase_close(Cpu *cpu)       { recomp_call(cpu, 0x10093D1Cu); return true; }

bool decomp_thunk_get_field_08(Cpu *cpu) {
    cpu->r[0] = mem_r32(cpu->r[0] + 8u);
    return true;
}

bool decomp_thunk_ret_ro_1009a0a8(Cpu *cpu) {
    cpu->r[0] = 0x1009A0A8u;
    return true;
}

bool decomp_thunk_copy_u32_ptr(Cpu *cpu) {
    mem_w32(cpu->r[1], mem_r32(cpu->r[0]));
    return true;
}

/* 0x10094964, 0x100949C8: RPointerArray<T>::ResetAndDestroy() */
bool decomp_rptrarray_reset_destroy(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    recomp_call(cpu, 0x100937FCu); /* RPointerArrayBase::Count() */
    int32_t count = (int32_t)cpu->r[0];
    uint32_t entries = mem_r32(self + 4u);
    mem_w32(self, 0);
    for (int32_t i = 0; i < count; i++) {
        uint32_t obj = mem_r32(entries + (uint32_t)i * 4u);
        if (obj != 0) {
            uint32_t vtbl = mem_r32(obj);
            uint32_t dtor = mem_r32(vtbl + 8u);
            cpu->r[0] = obj;
            cpu->r[1] = 3;
            recomp_call(cpu, dtor);
        }
    }
    cpu->r[0] = self;
    recomp_call(cpu, 0x1009384Cu); /* RPointerArrayBase::Reset() */
    return true;
}

/* 0x10094A2C: CArrayPtr<T>::ResetAndDestroy() */
bool decomp_carrayptr_reset_destroy(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    for (int32_t i = 0; i < (int32_t)mem_r32(self + 4u); i++) {
        cpu->r[0] = self;
        cpu->r[1] = (uint32_t)i;
        recomp_call(cpu, 0x100930ACu); /* CArrayFixBase::At(int) */
        uint32_t obj = mem_r32(cpu->r[0]);
        if (obj != 0) {
            uint32_t vtbl = mem_r32(obj);
            uint32_t dtor = mem_r32(vtbl + 8u);
            cpu->r[0] = obj;
            cpu->r[1] = 3;
            recomp_call(cpu, dtor);
        }
    }
    cpu->r[0] = self;
    recomp_call(cpu, 0x100930BCu); /* CArrayFixBase::Reset() */
    return true;
}

/* ================= Destructor Thunks ================= */
bool decomp_thunk_dtor_10067cb0(Cpu *cpu) { recomp_call(cpu, 0x10067CB0u); return true; }

bool decomp_thunk_dtor_1009b90c(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t flags = cpu->r[1];
    mem_w32(self + 0x0Cu, 0x1009B90Cu);
    if (flags & 1u) {
        recomp_call(cpu, 0x10092DDCu); /* __builtin_delete */
    }
    return true;
}

bool decomp_thunk_dtor_1004c3b0(Cpu *cpu) { recomp_call(cpu, 0x1004C3B0u); return true; }

bool decomp_thunk_dtor_1009be3c(Cpu *cpu) {
    mem_w32(cpu->r[0], 0x1009BE3Cu);
    recomp_call(cpu, 0x10092D6Cu); /* CBase::~CBase() */
    return true;
}

bool decomp_thunk_ceikapp_dtor(Cpu *cpu) { recomp_call(cpu, 0x10092BECu); return true; }

bool decomp_thunk_cond_delete(Cpu *cpu) {
    if (cpu->r[1] & 1u) {
        recomp_call(cpu, 0x10092DDCu); /* __builtin_delete */
    }
    return true;
}

bool decomp_thunk_carrayfix_dtor(Cpu *cpu) { recomp_call(cpu, 0x1009377Cu); return true; }

/* 0x10094B8C: initialize 5 homogeneous 4D vectors to (0, 0, 0, 1.0) and count = 0 */
bool decomp_thunk_init_5vec4(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    for (uint32_t i = 0; i < 5; i++) {
        uint32_t base = self + i * 0x10u;
        mem_w32(base + 0u, 0);
        mem_w32(base + 4u, 0);
        mem_w32(base + 8u, 0);
        mem_w32(base + 12u, 0x1000u);
    }
    mem_w32(self + 0x54u, 0);
    return true;
}

/* ================= Multiple-Inheritance This-Adjustment Thunks ================= */
#define DEF_MI_THUNK(name, off, tgt) \
    bool name(Cpu *cpu) { cpu->r[0] -= (uint32_t)(off); recomp_call(cpu, (tgt)); return true; }

DEF_MI_THUNK(decomp_mi_m0c_10001354, 0x0C, 0x10001354u)
DEF_MI_THUNK(decomp_mi_m14_10092afc, 0x14, 0x10092AFCu)
DEF_MI_THUNK(decomp_mi_m14_10092d3c, 0x14, 0x10092D3Cu)
DEF_MI_THUNK(decomp_mi_m14_10092b0c, 0x14, 0x10092B0Cu)
DEF_MI_THUNK(decomp_mi_m18_10092bdc, 0x18, 0x10092BDCu)
DEF_MI_THUNK(decomp_mi_m1c_10092bcc, 0x1C, 0x10092BCCu)
DEF_MI_THUNK(decomp_mi_m1c_10092bbc, 0x1C, 0x10092BBCu)
DEF_MI_THUNK(decomp_mi_m04_1000a91c, 0x04, 0x1000A91Cu)
DEF_MI_THUNK(decomp_mi_m04_1000a810, 0x04, 0x1000A810u)
DEF_MI_THUNK(decomp_mi_m04_1009280c, 0x04, 0x1009280Cu)
DEF_MI_THUNK(decomp_mi_m04_100927fc, 0x04, 0x100927FCu)
DEF_MI_THUNK(decomp_mi_m04_1000a6a4, 0x04, 0x1000A6A4u)

/* 0x10094ED4 -> 0x1000460C (inline Arena observer callback) */
bool decomp_mi_m04_1000460c(Cpu *cpu) {
    uint32_t self = cpu->r[0] - 4u;
    cpu->r[0] = self;
    if (mem_r8(cpu->r[1]) == 0) {
        mem_w32(self + 0xCC4u, mem_r32(cpu->r[2] + 4u));
        mem_w32(self + 0x298u, 1);
    }
    return true;
}

DEF_MI_THUNK(decomp_mi_m04_100048a0, 0x04, 0x100048A0u)
DEF_MI_THUNK(decomp_mi_m04_10004a20, 0x04, 0x10004A20u)
DEF_MI_THUNK(decomp_mi_m04_10004d74, 0x04, 0x10004D74u)
DEF_MI_THUNK(decomp_mi_m04_10004c70, 0x04, 0x10004C70u)
DEF_MI_THUNK(decomp_mi_m34_1009419c, 0x34, 0x1009419Cu)
DEF_MI_THUNK(decomp_mi_m38_1009418c, 0x38, 0x1009418Cu)
DEF_MI_THUNK(decomp_mi_m3c_100940ec, 0x3C, 0x100940ECu)
DEF_MI_THUNK(decomp_mi_m40_1009412c, 0x40, 0x1009412Cu)
DEF_MI_THUNK(decomp_mi_m40_1009410c, 0x40, 0x1009410Cu)
DEF_MI_THUNK(decomp_mi_m40_1009414c, 0x40, 0x1009414Cu)
DEF_MI_THUNK(decomp_mi_m40_1009416c, 0x40, 0x1009416Cu)
DEF_MI_THUNK(decomp_mi_m40_1009413c, 0x40, 0x1009413Cu)
DEF_MI_THUNK(decomp_mi_m40_1009411c, 0x40, 0x1009411Cu)
DEF_MI_THUNK(decomp_mi_m40_100940fc, 0x40, 0x100940FCu)
DEF_MI_THUNK(decomp_mi_m40_1009415c, 0x40, 0x1009415Cu)
DEF_MI_THUNK(decomp_mi_m40_1009417c, 0x40, 0x1009417Cu)
DEF_MI_THUNK(decomp_mi_m48_10092d1c, 0x48, 0x10092D1Cu)
DEF_MI_THUNK(decomp_mi_m4c_10092d2c, 0x4C, 0x10092D2Cu)
DEF_MI_THUNK(decomp_mi_m08_10069b40, 0x08, 0x10069B40u)

/* 0x10095034 -> 0x10002064 (CArenaOnline::HasCredentials) */
bool decomp_mi_m08_10002064(Cpu *cpu) {
    uint32_t self = cpu->r[0] - 8u;
    uint32_t len1 = 0;
    while (mem_r8(self + 0x2A0u + len1) != 0) len1++;
    if (len1 == 0) {
        cpu->r[0] = 0;
        return true;
    }
    uint32_t len2 = 0;
    while (mem_r8(self + 0x2FCu + len2) != 0) len2++;
    cpu->r[0] = (len2 != 0) ? 1u : 0u;
    return true;
}

DEF_MI_THUNK(decomp_mi_m08_10001e94, 0x08, 0x10001E94u)
DEF_MI_THUNK(decomp_mi_m08_1000171c, 0x08, 0x1000171Cu)
DEF_MI_THUNK(decomp_mi_m08_10001a08, 0x08, 0x10001A08u)

/* 0x10095054 -> 0x10001A00 */
bool decomp_mi_m08_10001a00(Cpu *cpu) {
    uint32_t self = cpu->r[0] - 8u;
    cpu->r[0] = mem_r32(self + 0x10u);
    recomp_call(cpu, 0x100942DCu);
    return true;
}

DEF_MI_THUNK(decomp_mi_m08_10001900, 0x08, 0x10001900u)
DEF_MI_THUNK(decomp_mi_m08_100018bc, 0x08, 0x100018BCu)
DEF_MI_THUNK(decomp_mi_m08_10001958, 0x08, 0x10001958u)

/* 0x10095074 -> 0x100019EC */
bool decomp_mi_m08_100019ec(Cpu *cpu) {
    uint32_t self = cpu->r[0] - 8u;
    if (mem_r32(self + 0x29Cu) != 0) {
        cpu->r[0] = mem_r32(self + 0x10u);
        recomp_call(cpu, 0x1009433Cu);
    }
    return true;
}

DEF_MI_THUNK(decomp_mi_m08_10001a38, 0x08, 0x10001A38u)
DEF_MI_THUNK(decomp_mi_m08_10002b7c, 0x08, 0x10002B7Cu)
DEF_MI_THUNK(decomp_mi_m08_100020c8, 0x08, 0x100020C8u)
DEF_MI_THUNK(decomp_mi_m08_100015a4, 0x08, 0x100015A4u)
DEF_MI_THUNK(decomp_mi_m08_10001f24, 0x08, 0x10001F24u)

/* 0x100950AC -> 0x10095308 (sub r0,#8; return mem_r32(r0+0x10) != 0) */
bool decomp_mi_m08_is_active(Cpu *cpu) {
    uint32_t self = cpu->r[0] - 8u;
    cpu->r[0] = (mem_r32(self + 0x10u) != 0) ? 1u : 0u;
    return true;
}

DEF_MI_THUNK(decomp_mi_m08_10001fd0, 0x08, 0x10001FD0u)

/* 0x100950BC -> 0x100954A4 (sub r0,#8; mem_w32(r0+0x2400, r1)) */
bool decomp_mi_m08_set_profile(Cpu *cpu) {
    uint32_t self = cpu->r[0] - 8u;
    mem_w32(self + 0x2400u, cpu->r[1]);
    return true;
}

/* ================= Inline UI / Engine Getters & Setters ================= */
bool decomp_thunk_set_flag18_0(Cpu *cpu) { mem_w8(cpu->r[0] + 0x18u, 0); return true; }
bool decomp_thunk_set_flag18_1(Cpu *cpu) { mem_w8(cpu->r[0] + 0x18u, 1); return true; }
bool decomp_thunk_add_24(Cpu *cpu)       { cpu->r[0] += 0x24u; return true; }
bool decomp_thunk_get_f8(Cpu *cpu)       { cpu->r[0] = mem_r32(cpu->r[0] + 0xF8u); return true; }

bool decomp_thunk_get_parent_scale(Cpu *cpu) {
    uint32_t p = mem_r32(cpu->r[0] + 0x130u);
    if (p != 0) {
        uint32_t inner = mem_r32(p);
        if (inner != 0) {
            cpu->r[0] = mem_r32(inner + 0xF8u);
            return true;
        }
    }
    cpu->r[0] = 0x1000u;
    return true;
}

bool decomp_thunk_get_134(Cpu *cpu)      { cpu->r[0] = mem_r32(cpu->r[0] + 0x134u); return true; }
bool decomp_thunk_get_130(Cpu *cpu)      { cpu->r[0] = mem_r32(cpu->r[0] + 0x130u); return true; }
bool decomp_thunk_get_14c(Cpu *cpu)      { cpu->r[0] = mem_r32(cpu->r[0] + 0x14Cu); return true; }
bool decomp_thunk_get_12c(Cpu *cpu)      { cpu->r[0] = mem_r32(cpu->r[0] + 0x12Cu); return true; }
bool decomp_thunk_hide_flag19(Cpu *cpu)  { mem_w8(cpu->r[0] + 0x19u, 0); return true; }
bool decomp_thunk_show_flag19(Cpu *cpu)  { mem_w8(cpu->r[0] + 0x19u, 1); return true; }

/* 0x10095284: CEditableLabelWidget::SetFocused(bool) */
bool decomp_thunk_edit_set_focused(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t val = cpu->r[1];
    mem_w8(self + 0xE4u, (uint8_t)val);
    if (mem_r8(self + 0xE4u) != 0) {
        mem_w32(self + 0x11Cu, 0x800u);
        mem_w32(self + 0x118u, 0x1000u);
    }
    if (val == 0) {
        mem_w8(self + 0x159u, 0);
    }
    return true;
}

/* 0x100952B4, 0x100952D4: CMenuWidget::SetFocused(bool) */
bool decomp_thunk_widget_set_focused(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t val = cpu->r[1];
    mem_w8(self + 0xE4u, (uint8_t)val);
    if (mem_r8(self + 0xE4u) != 0) {
        mem_w32(self + 0x11Cu, 0x800u);
        mem_w32(self + 0x118u, 0x1000u);
    }
    return true;
}

bool decomp_thunk_widget_clear_focused(Cpu *cpu) { mem_w8(cpu->r[0] + 0xE4u, 0); return true; }
bool decomp_thunk_get_u8_48(Cpu *cpu)            { cpu->r[0] = mem_r8(cpu->r[0] + 0x48u); return true; }

/* 0x1009531C: CAsciiLabelWidget::Draw(CRenderer *) */
bool decomp_thunk_ascii_label_draw(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t rend = cpu->r[1];

    if (mem_r8(self + 0x120u) != 0) {
        recomp_call(cpu, 0x100515A4u); /* CMenuItem::Draw */
        return true;
    }

    cpu->r[0] = rend;
    cpu->r[1] = 0xFFFFFFFDu; /* ~2 */
    recomp_call(cpu, 0x1002D0E8u); /* CRenderer::SetBlendMask */

    cpu->r[13] -= 0x10u;
    mem_w32(cpu->r[13] + 0x0u, mem_r32(self + 0x144u));
    mem_w32(cpu->r[13] + 0x4u, mem_r32(self + 0x148u));
    mem_w32(cpu->r[13] + 0x8u, mem_r32(self + 0x134u));
    mem_w32(cpu->r[13] + 0xCu, 0);
    cpu->r[0] = rend;
    cpu->r[1] = mem_r32(self + 0x0Cu);
    cpu->r[2] = mem_r32(self + 0x08u);
    cpu->r[3] = mem_r32(self + 0x130u);
    recomp_call(cpu, 0x10038508u);
    cpu->r[13] += 0x10u;

    cpu->r[0] = rend;
    cpu->r[1] = 0xFFFFFFFFu;
    recomp_call(cpu, 0x1002D0E8u);
    return true;
}

/* 0x1009539C: Reset 0x20-byte struct */
bool decomp_thunk_reset_1c_struct(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t full = cpu->r[1];
    mem_w8(self, 0);
    mem_w32(self + 0x0Cu, 0);
    mem_w32(self + 0x10u, 0);
    mem_w32(self + 0x14u, 0);
    mem_w32(self + 0x18u, 0);
    if (full != 0) {
        mem_w32(self + 0x04u, 0);
        mem_w32(self + 0x08u, 0);
        mem_w32(self + 0x1Cu, 0xFFFFu);
    }
    return true;
}

/* 0x100953D0: Zero Arena user-profile buffers (0x340 bytes in blocks via Mem::FillZ) */
bool decomp_thunk_zero_arena_profile(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    static const uint32_t offs[] = {
        0x000, 0x040, 0x080, 0x100, 0x100, 0x140, 0x180, 0x1C0, 0x240, 0x2C0, 0x0C0
    };
    static const uint32_t lens[] = {
        0x040, 0x040, 0x040, 0x040, 0x040, 0x040, 0x040, 0x080, 0x080, 0x080, 0x040
    };
    for (uint32_t i = 0; i < 11; i++) {
        cpu->r[0] = self + offs[i];
        cpu->r[1] = lens[i];
        recomp_call(cpu, 0x10092E2Cu); /* Mem::FillZ */
    }
    return true;
}

bool decomp_thunk_set_u8_48(Cpu *cpu) { mem_w8(cpu->r[0] + 0x48u, (uint8_t)cpu->r[1]); return true; }

/* 0x100954B0: Copy 8-byte BT address into engine+0x1D00 */
bool decomp_thunk_copy_bt_addr(Cpu *cpu) {
    uint32_t dst = cpu->r[0] + 0x1D00u;
    uint32_t src = cpu->r[1];
    mem_w32(dst, mem_r32(src));
    mem_w32(dst + 4u, mem_r32(src + 4u));
    return true;
}

bool decomp_thunk_set_134(Cpu *cpu) { mem_w32(cpu->r[0] + 0x134u, cpu->r[1]); return true; }

bool decomp_thunk_set_12c_clr_130(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    mem_w32(self + 0x12Cu, cpu->r[1]);
    mem_w32(self + 0x130u, 0);
    return true;
}

bool decomp_thunk_set_u8_01(Cpu *cpu) { mem_w8(cpu->r[0] + 1u, (uint8_t)cpu->r[1]); return true; }
