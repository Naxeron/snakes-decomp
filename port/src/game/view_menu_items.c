/*
 * Clean-room C decompilation of Snakes (6r45_1.app) Menu Page Refresh,
 * Per-Frame Page Update, Arena Form Validators & OBEX/SIS Callbacks
 * (0x10028AC4..0x1002C397 + 14 MI thunks = 36 entries, ~3,660 ARM insns).
 */
#include "view.h"
#include "engine.h"
#include "../ui/menu_port_options.h"
#include "../runtime/mem.h"

#include <string.h>

extern void recomp_call(Cpu *cpu, uint32_t addr);

/* ================= Imported Symbian Stubs ================= */
#define IMP_GC2_DISCONNECT_CLIENT       0x1009242Cu
#define IMP_BUILTIN_DELETE              0x10092DDCu
#define IMP_TBUFBASE16_CTOR             0x10092E0Cu
#define IMP_MEM_FILLZ                   0x10092E2Cu
#define IMP_USER_TICK_COUNT             0x10092E8Cu
#define IMP_TDES16_SET_LENGTH           0x10092ECCu
#define IMP_TDES16_APPEND_CHAR          0x10092EDCu
#define IMP_TDESC16_ATC                 0x10092EECu
#define IMP_TDATETIME_SET               0x10092EFCu
#define IMP_TDESC16_COMPARE             0x10092FCCu
#define IMP_TPTRC16_CTOR_PTR            0x1009312Cu
#define IMP_TDES16_APPEND_DES           0x100931FCu
#define IMP_TDES16_PTRZ                 0x1009321Cu
#define IMP_TDES16_APPEND_NUM           0x1009328Cu
#define IMP_TTIME_HOMETIME              0x100933ACu
#define IMP_TTIME_DATETIME              0x100933BCu
#define IMP_TTIME_CTOR_DATETIME         0x100933CCu
#define IMP_TTIME_YEARS_FROM            0x100933DCu
#define IMP_TDESC16_MATCH               0x100933ECu
#define IMP_TDESC16_LOCATE              0x100933FCu
#define IMP_TDESC16_LOCATE_REV          0x1009340Cu
#define IMP_TDES16_NUM                  0x1009341Cu
#define IMP_HBUFC16_NEW_L               0x1009342Cu
#define IMP_HBUFC16_DES                 0x1009343Cu
#define IMP_TBTSOCKADDR_BTADDR          0x1009427Cu

/* ================= Internal Guest Call Targets ================= */
#define FN_ENGINE_MP_HOST_GAME          0x1000DA80u
#define FN_ENGINE_MP_DISCONNECT_ALL     0x1000E544u
#define FN_ENGINE_MP_ACCEPT_PLAYER      0x1000EEA0u
#define FN_ENGINE_SET_STATE             0x10014114u
#define FN_ENGINE_SAVE_SETTINGS_L       0x10020948u
#define FN_VIEW_BUILD_APP_PATH          0x1002384Cu
#define FN_VIEW_GET_APP_FULL_NAME       0x100238E4u
#define FN_BACKLIGHT_GET_ELAPSED        0x10024898u
#define FN_ARENA_LOAD_LEVEL_HEADER      0x10045B70u
#define FN_MENU_PUSH_PAGE               0x100500B8u
#define FN_MENU_FIND_PAGE               0x100501E8u
#define FN_MENU_POP_PAGE                0x1005021Cu
#define FN_MENU_REFRESH                 0x10050364u
#define FN_MENU_CLEAR_STACK             0x100503D0u
#define FN_MENU_SET_FOCUSED_WIDGET      0x10050734u
#define FN_PAGE_FIND_ITEM               0x10052878u
#define FN_SLIDER_SET_VALUE             0x10066738u
#define FN_PROGRESS_SET_VALUE           0x100676B0u
#define FN_TEXT_SET_TDESC               0x10067E00u
#define FN_TEXT_SET_WSTR                0x10067E84u
#define FN_OBEX_SENDER_NEW_L            0x10068440u
#define FN_OBEX_SENDER_CONNECT          0x10068E30u
#define FN_OBEX_SENDER_SEND_FILE        0x10068E60u
#define FN_OBEX_SENDER_SEND_NEXT        0x10068ECCu
#define FN_SCORE_GET_VALUE              0x1007DB58u
#define FN_SCORE_GET_NAME               0x1007DB68u
#define FN_SCORE_GET_RANK               0x1007DB80u
#define FN_LOC_INSTANCE                 0x1008D4C8u
#define FN_LOC_GET_STR                  0x1008D7F4u
#define FN_LOC_FORMAT_STR               0x1008D81Cu

/* ================= Rodata Constants ================= */
#define STR_SCORE_SEP                   0x10097DDCu /* L" - " */
#define STR_SIS_FILE_NAME               0x10097E60u
#define STR_EMAIL_PATTERN_DES           0x10097E78u
#define STR_SLASH_SEP                   0x10097E90u
#define STR_SIS_NEXT_NAME               0x10097E94u
#define STR_EMPTY_DES                   0x10097F30u

/* ================= Small Call Helpers ================= */
static inline uint32_t gcall0(Cpu *cpu, uint32_t fn) {
    recomp_call(cpu, fn);
    return cpu->r[0];
}
static inline uint32_t gcall1(Cpu *cpu, uint32_t fn, uint32_t a0) {
    cpu->r[0] = a0;
    recomp_call(cpu, fn);
    return cpu->r[0];
}
static inline uint32_t gcall2(Cpu *cpu, uint32_t fn, uint32_t a0, uint32_t a1) {
    cpu->r[0] = a0; cpu->r[1] = a1;
    recomp_call(cpu, fn);
    return cpu->r[0];
}
static inline uint32_t gcall3(Cpu *cpu, uint32_t fn, uint32_t a0, uint32_t a1, uint32_t a2) {
    cpu->r[0] = a0; cpu->r[1] = a1; cpu->r[2] = a2;
    recomp_call(cpu, fn);
    return cpu->r[0];
}
static inline uint32_t vcall0(Cpu *cpu, uint32_t obj, uint32_t voff) {
    uint32_t fn = mem_r32(mem_r32(obj) + voff);
    return gcall1(cpu, fn, obj);
}
static inline uint32_t vcall1(Cpu *cpu, uint32_t obj, uint32_t voff, uint32_t a1) {
    uint32_t fn = mem_r32(mem_r32(obj) + voff);
    return gcall2(cpu, fn, obj, a1);
}
static inline uint32_t vcall2(Cpu *cpu, uint32_t obj, uint32_t voff, uint32_t a1, uint32_t a2) {
    uint32_t fn = mem_r32(mem_r32(obj) + voff);
    return gcall3(cpu, fn, obj, a1, a2);
}

static inline uint32_t menu_page_ticks(Cpu *cpu, uint32_t eng) {
    uint32_t mgr = mem_r32(eng + ENG_OFF_MENU_MGR);
    uint32_t vtbl = mem_r32(mgr + 8u);
    return gcall1(cpu, mem_r32(vtbl + 8u), mgr + 4u);
}

static inline void menu_push_id(Cpu *cpu, uint32_t eng, uint32_t page_id, uint32_t anim) {
    uint32_t mgr = mem_r32(eng + ENG_OFF_MENU_MGR);
    uint32_t pg = gcall2(cpu, FN_MENU_FIND_PAGE, mgr, page_id);
    gcall3(cpu, FN_MENU_PUSH_PAGE, mgr, pg, anim);
}

static inline void menu_clear_and_push_anim(Cpu *cpu, uint32_t eng, uint32_t page_id, uint32_t anim) {
    uint32_t mgr = mem_r32(eng + ENG_OFF_MENU_MGR);
    gcall2(cpu, FN_MENU_CLEAR_STACK, mgr, 0);
    uint32_t pg = gcall2(cpu, FN_MENU_FIND_PAGE, mgr, page_id);
    gcall3(cpu, FN_MENU_PUSH_PAGE, mgr, pg, anim);
}

static inline void set_widget_loc_text(Cpu *cpu, uint32_t widget, uint32_t loc, uint32_t str_id) {
    uint32_t str = gcall2(cpu, FN_LOC_GET_STR, loc, str_id);
    vcall1(cpu, widget, 0x40, str);
}

static void format_u32_utf16(uint32_t dst_va, uint32_t val, uint32_t min_digits, uint32_t buf_chars) {
    for (uint32_t i = 0; i < buf_chars; i++) mem_w16(dst_va + i * 2u, 0);
    uint32_t digits = 0;
    uint32_t tmp = val;
    while (tmp != 0) {
        tmp /= 10u;
        digits++;
    }
    if (min_digits >= digits) digits = min_digits;
    if (digits > buf_chars) return;
    if (min_digits != 0) {
        uint32_t pos = digits;
        uint32_t rem_min = min_digits;
        uint32_t v = val;
        do {
            pos--;
            uint32_t q = v / 10u;
            uint32_t r = v - q * 10u;
            mem_w16(dst_va + pos * 2u, (uint16_t)(r + '0'));
            rem_min = (rem_min != 0) ? (rem_min - 1u) : 0u;
            v = q;
        } while (rem_min != 0 || v != 0);
    } else if (val != 0) {
        uint32_t pos = digits;
        uint32_t v = val;
        while (v != 0) {
            pos--;
            uint32_t q = v / 10u;
            uint32_t r = v - q * 10u;
            mem_w16(dst_va + pos * 2u, (uint16_t)(r + '0'));
            v = q;
        }
    }
}

static int32_t wstr_cmp_guest(uint32_t a_va, uint32_t b_va) {
    if (!a_va || !b_va) return -2;
    for (;;) {
        uint16_t ca = mem_r16(a_va);
        uint16_t cb = mem_r16(b_va);
        if (ca == 0 || cb == 0 || ca != cb) {
            if (ca == cb) return 0;
            return (ca > cb) ? 1 : -1;
        }
        a_va += 2;
        b_va += 2;
    }
}

static void wstr_cat_guest(uint32_t dst_va, uint32_t src_va) {
    if (!dst_va || !src_va) return;
    while (mem_r16(dst_va) != 0) dst_va += 2;
    for (;;) {
        uint16_t ch = mem_r16(src_va);
        mem_w16(dst_va, ch);
        src_va += 2;
        dst_va += 2;
        if (ch == 0) break;
    }
}

static inline void append_ascii_to_tdes16(Cpu *cpu, uint32_t des_va, uint32_t ascii_va, int32_t max_len) {
    gcall2(cpu, IMP_TDES16_SET_LENGTH, des_va, 0);
    for (int32_t rem = max_len; rem > 0; rem--) {
        uint8_t ch = mem_r8(ascii_va);
        if (ch == 0) break;
        ascii_va++;
        gcall2(cpu, IMP_TDES16_APPEND_CHAR, des_va, ch);
    }
}

static int32_t simple_atoi(const char *s) {
    while (*s == '\t' || *s == ' ') s++;
    char sign = *s;
    if (sign == '+' || sign == '-') s++;
    int32_t val = 0;
    while (*s >= '0' && *s <= '9') {
        val = val * 10 + (*s - '0');
        s++;
    }
    return (sign == '-') ? -val : val;
}

/* ========================================================================= */
/*  0x10028AC4: CgameEngine::FormatPlayerScore(int slot, uint16_t *out)      */
/* ========================================================================= */
bool decomp_engine_format_player_score(Cpu *cpu) {
    uint32_t eng  = cpu->r[0];
    uint32_t slot = cpu->r[1];
    uint32_t out  = cpu->r[2];

    uint32_t name = gcall1(cpu, IMP_TDES16_PTRZ, eng + 0xE00u + slot * 0x230u);
    if (name && out) {
        uint32_t d = out, s = name;
        for (;;) {
            uint16_t ch = mem_r16(s);
            mem_w16(d, ch);
            s += 2; d += 2;
            if (ch == 0) break;
        }
    }
    wstr_cat_guest(out, STR_SCORE_SEP);

    uint32_t snake = mem_r32(eng + ENG_OFF_SNAKES + slot * 4u);
    uint32_t score = mem_r32(snake + 0xC3Cu);

    uint32_t sp_save = cpu->r[13];
    cpu->r[13] -= 0x40u;
    uint32_t num_va = cpu->r[13];
    format_u32_utf16(num_va, score, 1, 0x20);
    wstr_cat_guest(out, num_va);
    cpu->r[13] = sp_save;
    return true;
}

/* ========================================================================= */
/*  0x10028CC0: CgameEngine::OnPageLeave (no-op) + thunk 0x10094F3C          */
/* ========================================================================= */
bool decomp_engine_on_page_leave(Cpu *cpu) {
    (void)cpu;
    return true;
}

bool decomp_engine_on_page_leave_thunk(Cpu *cpu) {
    cpu->r[0] -= 4u;
    return decomp_engine_on_page_leave(cpu);
}

/* ========================================================================= */
/*  0x10028CC4: CgameEngine::OnRefreshPage(CMenuPage *) + thunk 0x10094F4C   */
/* ========================================================================= */
bool decomp_engine_on_refresh_page(Cpu *cpu) {
    uint32_t eng  = cpu->r[0];
    uint32_t page = cpu->r[1];
    uint32_t page_id = mem_r32(page + 0x1Cu);

    switch (page_id) {
    case 0x45C: { /* MP Pause Overlay */
        uint32_t w_cont = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x0E);
        uint32_t w_name = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x44);
        uint32_t pauser = mem_r8(eng + 0x32Cu);
        uint32_t ptrz = gcall1(cpu, IMP_TDES16_PTRZ, eng + 0xE00u + pauser * 0x230u);
        gcall2(cpu, FN_TEXT_SET_WSTR, w_name, ptrz);
        vcall0(cpu, w_cont, 0x14);
        if (mem_r32(eng + 0x17A4u) == pauser) vcall0(cpu, w_cont, 0x0C);
        else vcall0(cpu, w_cont, 0x10);
        break;
    }

    case 0x3F0: { /* Audio Sliders */
        uint32_t w;
        w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x22);
        vcall0(cpu, w, 0x0C);
        gcall2(cpu, FN_SLIDER_SET_VALUE, w, mem_r32(eng + ENG_OFF_SFX_VOL) << 12);

        w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x23);
        vcall0(cpu, w, 0x0C);
        gcall2(cpu, FN_SLIDER_SET_VALUE, w, mem_r32(eng + ENG_OFF_MUSIC_VOL) << 12);

        w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x24);
        vcall0(cpu, w, 0x0C);
        gcall2(cpu, FN_SLIDER_SET_VALUE, w, mem_r32(eng + ENG_OFF_MASTER_VOL) << 12);
        menu_port_refresh_page(cpu, eng, page, page_id);
        break;
    }

    case 0x442: { /* Bluetooth Options */
        uint32_t loc = mem_r32(mem_r32(eng + ENG_OFF_MENU_MGR) + 0x28Cu);
        uint32_t w_pwr = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0xAF);
        set_widget_loc_text(cpu, w_pwr, loc, mem_r8(eng + 0x344u) ? 0x5DED825Bu : 0x5DED825Cu);

        uint32_t w_name = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0xAE);
        uint32_t ptrz = gcall1(cpu, IMP_TDES16_PTRZ, eng + 0x9C4u);
        gcall2(cpu, FN_TEXT_SET_WSTR, w_name, ptrz);
        break;
    }

    case 0x414: { /* Online Rankings Display */
        static const uint32_t kRankItems[5][3] = {
            { 0x68, 0x5E, 0x63 },
            { 0x69, 0x5F, 0x64 },
            { 0x6A, 0x60, 0x65 },
            { 0x6B, 0x61, 0x66 },
            { 0x6C, 0x62, 0x67 },
        };
        uint32_t loc = mem_r32(mem_r32(eng + ENG_OFF_MENU_MGR) + 0x28Cu);
        uint32_t w_hdr1 = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x88);
        uint32_t w_hdr2 = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x5C);
        if (!w_hdr1 || !w_hdr2) break;

        uint32_t mode = mem_r32(eng + 0x17F54u);
        if (mode == 0) set_widget_loc_text(cpu, w_hdr1, loc, 0x5DED81C6u);
        if (mem_r32(eng + 0x17F54u) == 1) set_widget_loc_text(cpu, w_hdr1, loc, 0x5DED81C7u);
        if (mem_r32(eng + 0x17F58u) == 1) set_widget_loc_text(cpu, w_hdr2, loc, 0x5DED81C9u);
        if (mem_r32(eng + 0x17F58u) == 0) set_widget_loc_text(cpu, w_hdr2, loc, 0x5DED81C8u);

        mem_w32(eng + 0x8398u, eng + 0x839Cu);

        uint32_t sp_save = cpu->r[13];
        cpu->r[13] -= 0x80u;
        uint32_t num_va = cpu->r[13];

        for (int i = 0; i < 5; i++) {
            uint32_t rec_off = (uint32_t)i * 0x2CCu;

            uint32_t w0 = gcall2(cpu, FN_PAGE_FIND_ITEM, page, kRankItems[i][0]);
            int32_t rank = (int32_t)gcall3(cpu, FN_SCORE_GET_RANK,
                mem_r32(eng + 0x8398u) + rec_off,
                mem_r32(eng + 0x17F54u), mem_r32(eng + 0x17F58u));
            if (rank > 0) {
                format_u32_utf16(num_va, (uint32_t)rank, 1, 0x40);
                gcall2(cpu, FN_TEXT_SET_WSTR, w0, num_va);
                vcall0(cpu, w0, 0x14);
            } else {
                vcall0(cpu, w0, 0x18);
            }

            uint32_t w1 = gcall2(cpu, FN_PAGE_FIND_ITEM, page, kRankItems[i][1]);
            if (rank > 0) {
                uint32_t nm = gcall3(cpu, FN_SCORE_GET_NAME,
                    mem_r32(eng + 0x8398u) + rec_off,
                    mem_r32(eng + 0x17F54u), mem_r32(eng + 0x17F58u));
                gcall2(cpu, FN_TEXT_SET_TDESC, w1, nm);
                vcall0(cpu, w1, 0x14);
            } else {
                vcall0(cpu, w1, 0x18);
            }

            uint32_t w2 = gcall2(cpu, FN_PAGE_FIND_ITEM, page, kRankItems[i][2]);
            if (rank > 0) {
                uint32_t val = gcall3(cpu, FN_SCORE_GET_VALUE,
                    mem_r32(eng + 0x8398u) + rec_off,
                    mem_r32(eng + 0x17F54u), mem_r32(eng + 0x17F58u));
                format_u32_utf16(num_va, val, 1, 0x40);
                gcall2(cpu, FN_TEXT_SET_WSTR, w2, num_va);
                vcall0(cpu, w2, 0x14);
            } else {
                vcall0(cpu, w2, 0x18);
            }
        }
        cpu->r[13] = sp_save;
        break;
    }

    case 0x40E: { /* MP Game Setup */
        uint32_t loc = mem_r32(mem_r32(eng + ENG_OFF_MENU_MGR) + 0x28Cu);
        int32_t total_lvls = (int32_t)mem_r32(eng + 0x1D90u);
        uint32_t found = 1;
        if (mem_r8(eng + 0x338u) == 0) {
            found = 0;
            int32_t cur = (int32_t)mem_r32(eng + 0x1D88u);
            int32_t max_i = (int32_t)mem_r32(eng + 0x1D8Cu);
            if (cur >= 0 && max_i >= cur && max_i < total_lvls) {
                mem_w32(eng + 0x1D84u, (uint32_t)cur);
                while (cur <= max_i) {
                    uint32_t name_va = eng + ENG_OFF_LEVEL_NAMES + ((uint32_t)cur << 8);
                    if (wstr_cmp_guest(eng + 0x17BCu, name_va) == 0) {
                        found = 1;
                        break;
                    }
                    cur++;
                    mem_w32(eng + 0x1D84u, (uint32_t)cur);
                }
            }
            /* Cross-play fallback: if host selected an SP arena (e.g. S60v3 host -> N-Gage client),
             * scan the full level table case-insensitively so shared level-*.dat maps match. */
            if (found == 0 && total_lvls > 0 && total_lvls <= 100) {
                for (int32_t i = 0; i < total_lvls; i++) {
                    uint32_t name_va = eng + ENG_OFF_LEVEL_NAMES + ((uint32_t)i << 8);
                    uint32_t pa = eng + 0x17BCu, pb = name_va;
                    bool eq = true;
                    for (;;) {
                        uint16_t ca = mem_r16(pa), cb = mem_r16(pb);
                        if (ca >= 'A' && ca <= 'Z') ca = (uint16_t)(ca + 32u);
                        if (cb >= 'A' && cb <= 'Z') cb = (uint16_t)(cb + 32u);
                        if (ca != cb) { eq = false; break; }
                        if (ca == 0) break;
                        pa += 2u; pb += 2u;
                    }
                    if (eq) {
                        mem_w32(eng + 0x1D84u, (uint32_t)i);
                        found = 1;
                        break;
                    }
                }
            }
        } else {
            int32_t cur = (int32_t)mem_r32(eng + 0x1D84u);
            if (cur < 0 || cur >= total_lvls) found = 0;
        }

        if (found != 0) {
            uint32_t w51 = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x51);
            uint32_t lang = mem_r32(eng + ENG_OFF_LANG_ID);
            uint32_t lslot = (lang >= 1u && lang <= 5u) ? lang : 0u;
            uint32_t arena = mem_r32(eng + ENG_OFF_ARENA);
            mem_w32(w51 + 0x12Cu, 0);
            mem_w32(w51 + 0x130u, arena + (lslot << 8) + 0xF3F8u);
            mem_w32(eng + 0x1D08u, mem_r32(eng + 0x1D10u));
            mem_w32(eng + 0x1D0Cu, mem_r32(eng + 0x1D14u));
            uint32_t idx = mem_r32(eng + 0x1D84u);
            gcall3(cpu, FN_ARENA_LOAD_LEVEL_HEADER, arena, eng + ENG_OFF_LEVEL_NAMES + (idx << 8), 1);
            found = mem_r8(mem_r32(eng + ENG_OFF_ARENA) + 0xF3E7u);
        }

        if (found != 0) {
            uint32_t w52 = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x52);
            uint32_t arena = mem_r32(eng + ENG_OFF_ARENA);
            uint32_t sz = mem_r32(arena + 0xF310u);
            if (sz <= 3u) {
                static const uint32_t kSizeStrs[4] = { 0x5DED817Cu, 0x5DED817Du, 0x5DED817Eu, 0x5DED817Fu };
                set_widget_loc_text(cpu, w52, loc, kSizeStrs[sz]);
            }

            uint32_t w53 = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x53);
            uint32_t atype = mem_r32(mem_r32(eng + ENG_OFF_ARENA) + 0x2F0u);
            static const uint32_t kTypeStrs[10] = {
                0x5DED8180u, 0x5DED8181u, 0x5DED8182u, 0x5DED8183u, 0x5DED8184u,
                0u,          0x5DED8185u, 0x5DED8186u, 0x5DED8187u, 0x5DED8188u
            };
            if (atype <= 9u && kTypeStrs[atype] != 0) {
                set_widget_loc_text(cpu, w53, loc, kTypeStrs[atype]);
            }
        } else {
            uint32_t w52 = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x52);
            set_widget_loc_text(cpu, w52, loc, 0x5DED81F9u);
            uint32_t w53 = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x53);
            set_widget_loc_text(cpu, w53, loc, 0x5DED81F9u);
        }

        uint32_t wb0 = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0xB0);
        uint32_t secs = mem_r16(eng + 0x17B2u);
        uint32_t sp_save = cpu->r[13];
        cpu->r[13] -= 0x30u;
        uint32_t tptr_va = cpu->r[13] + 0x00u;
        uint32_t num_va  = cpu->r[13] + 0x10u;
        format_u32_utf16(num_va, secs, 0, 0x10);
        gcall2(cpu, IMP_TPTRC16_CTOR_PTR, tptr_va, num_va);
        uint32_t fmt = gcall3(cpu, FN_LOC_FORMAT_STR, loc, 0x5DED802Bu, tptr_va);
        vcall1(cpu, wb0, 0x40, fmt);
        cpu->r[13] = sp_save;
        break;
    }

    case 0x410: { /* SP Level Select */
        uint32_t loc = mem_r32(mem_r32(eng + ENG_OFF_MENU_MGR) + 0x28Cu);
        uint32_t cur = mem_r32(eng + 0x1D94u);
        uint32_t disp_num = mem_r32(eng + ENG_OFF_LEVEL_FLAGS + cur * 4u) + 1u;

        uint32_t sp_save = cpu->r[13];
        cpu->r[13] -= 0x30u;
        uint32_t tptr_va = cpu->r[13] + 0x00u;
        uint32_t num_va  = cpu->r[13] + 0x10u;
        format_u32_utf16(num_va, disp_num, 0, 0x10);
        uint32_t w50 = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x50);
        gcall2(cpu, IMP_TPTRC16_CTOR_PTR, tptr_va, num_va);
        uint32_t fmt = gcall3(cpu, FN_LOC_FORMAT_STR, loc, 0x5DED8284u, tptr_va);
        vcall1(cpu, w50, 0x40, fmt);
        cpu->r[13] = sp_save;

        uint32_t arena = mem_r32(eng + ENG_OFF_ARENA);
        uint32_t idx = mem_r32(eng + 0x1D94u);
        gcall3(cpu, FN_ARENA_LOAD_LEVEL_HEADER, arena, eng + ENG_OFF_LEVEL_NAMES + (idx << 8), 1);
        uint32_t w51 = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x51);
        if (mem_r8(mem_r32(eng + ENG_OFF_ARENA) + 0xF3E7u) != 0) {
            uint32_t lang = mem_r32(eng + ENG_OFF_LANG_ID);
            uint32_t lslot = (lang >= 1u && lang <= 5u) ? lang : 0u;
            gcall2(cpu, FN_TEXT_SET_WSTR, w51, mem_r32(eng + ENG_OFF_ARENA) + (lslot << 8) + 0xF3F8u);
        } else {
            set_widget_loc_text(cpu, w51, loc, 0x5DED81F9u);
        }
        break;
    }

    case 0x3EE: { /* Controls Rebinding */
        static const uint32_t kKeyIds[9] = { 0x33, 0x34, 0x35, 0x36, 0x37, 0x3B, 0x38, 0x39, 0x3A };
        uint32_t widgets[9];
        for (int i = 0; i < 9; i++) {
            widgets[i] = gcall2(cpu, FN_PAGE_FIND_ITEM, page, kKeyIds[i]);
        }
        uint32_t ok_w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x0C);
        vcall0(cpu, ok_w, 0x0C);

        for (int i = 0; i < 9; i++) {
            uint32_t w = widgets[i];
            uint32_t slot = mem_r32(w + 0x154u);
            uint32_t key_idx = mem_r32(eng + 0x196Cu + slot * 4u);
            uint32_t loc = mem_r32(mem_r32(eng + ENG_OFF_MENU_MGR) + 0x28Cu);
            mem_w32(w + 0x15Cu, key_idx);
            if (key_idx == 0) {
                set_widget_loc_text(cpu, w, loc, 0x5DED8154u);
                vcall0(cpu, ok_w, 0x10);
            } else if (key_idx >= 6u && key_idx <= 0x13u) {
                set_widget_loc_text(cpu, w, loc, 0x5DED815Au + (key_idx - 6u));
            }
        }
        break;
    }

    case 0x40D: { /* Host/Client MP Lobby */
        static const uint32_t kSlotBtns[4]   = { 0xB1, 0xB2, 0xB3, 0xB4 };
        static const uint32_t kAcceptBtns[4] = { 0xBA, 0xBB, 0xBC, 0xBD };
        static const uint32_t kKickBtns[4]   = { 0xB6, 0xB7, 0xB8, 0xB9 };
        static const uint32_t kNameLbls[4]   = { 0x26, 0x27, 0x28, 0x29 };

        uint32_t loc = mem_r32(mem_r32(eng + ENG_OFF_MENU_MGR) + 0x28Cu);
        uint32_t w_start = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 2);
        if (mem_r8(w_start + 0x19u) == 0) {
            for (int i = 0; i < 4; i++) {
                vcall0(cpu, gcall2(cpu, FN_PAGE_FIND_ITEM, page, kSlotBtns[i]), 0x10);
                vcall0(cpu, gcall2(cpu, FN_PAGE_FIND_ITEM, page, kKickBtns[i]), 0x10);
                vcall0(cpu, gcall2(cpu, FN_PAGE_FIND_ITEM, page, kAcceptBtns[i]), 0x10);
            }
            break;
        }

        uint32_t has_join_req = 0;
        uint32_t has_pending  = 0;

        for (uint32_t i = 0; i < 4u; i++) {
            uint32_t w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, kNameLbls[i]);
            uint32_t st = mem_r32(eng + 0x1840u + i * 4u);
            switch (st) {
            case 0:
                gcall2(cpu, FN_TEXT_SET_WSTR, w, mem_r32(eng + 0x348u + i * 4u));
                mem_w32(w + 0x134u, 0x888u);
                break;
            case 1:
                gcall2(cpu, FN_TEXT_SET_WSTR, w, mem_r32(eng + 0x348u + i * 4u));
                mem_w32(w + 0x134u, 0u);
                break;
            case 2: {
                uint32_t ptrz = gcall1(cpu, IMP_TDES16_PTRZ, eng + 0xE00u + i * 0x230u);
                gcall2(cpu, FN_TEXT_SET_WSTR, w, ptrz);
                mem_w32(w + 0x134u, mem_r32(eng + 0x1850u + i * 4u));
                break;
            }
            case 4:
                set_widget_loc_text(cpu, w, loc, 0x5DED826Bu);
                mem_w32(w + 0x134u, 0xFFFu);
                break;
            case 5: {
                has_join_req = 1;
                uint32_t ptrz = gcall1(cpu, IMP_TDES16_PTRZ, eng + 0xE00u + i * 0x230u);
                gcall2(cpu, FN_TEXT_SET_WSTR, w, ptrz);
                mem_w32(w + 0x134u, mem_r32(eng + 0x1850u + i * 4u));
                break;
            }
            case 6:
                set_widget_loc_text(cpu, w, loc, 0x5DED826Du);
                mem_w32(w + 0x134u, 0xFFFu);
                has_pending = 1;
                break;
            case 7:
            case 8:
                set_widget_loc_text(cpu, w, loc, 0x5DED826Eu);
                mem_w32(w + 0x134u, 0xFFFu);
                has_pending = 1;
                break;
            case 9:
                set_widget_loc_text(cpu, w, loc, 0x5DED826Fu);
                mem_w32(w + 0x134u, 0xFFFu);
                has_pending = 1;
                break;
            case 3:
            default:
                break;
            }
        }

        if (mem_r32(eng + 0x17A4u) == 0) {
            uint32_t w;
            w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0xB1);
            vcall0(cpu, w, 0x14); vcall0(cpu, w, 0x10);
            set_widget_loc_text(cpu, w, loc, 0x5DED8049u);

            w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0xB6);
            vcall0(cpu, w, 0x18); vcall0(cpu, w, 0x10);

            w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0xBA);
            vcall0(cpu, w, 0x18); vcall0(cpu, w, 0x10);

            mem_w8(eng + 0x183Cu, 1);

            for (uint32_t i = 1; i <= 3u; i++) {
                uint32_t st = mem_r32(eng + 0x1840u + i * 4u);
                if (st == 6u || st == 7u) {
                    w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, kKickBtns[i]);
                    vcall0(cpu, w, 0x18); vcall0(cpu, w, 0x10);
                    w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, kAcceptBtns[i]);
                    vcall0(cpu, w, 0x14); vcall0(cpu, w, 0x10);
                    w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, kSlotBtns[i]);
                    vcall0(cpu, w, 0x18); vcall0(cpu, w, 0x10);
                } else if (st == 5u) {
                    uint32_t had_focus = 0;
                    w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, kSlotBtns[i]);
                    if (mem_r8(w + 0xE4u) != 0) had_focus = 1;
                    vcall0(cpu, w, 0x18); vcall0(cpu, w, 0x10);

                    w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, kKickBtns[i]);
                    if (mem_r8(w + 0xE4u) != 0) had_focus = 1;
                    vcall0(cpu, w, 0x18); vcall0(cpu, w, 0x10);

                    w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, kAcceptBtns[i]);
                    vcall0(cpu, w, 0x14);
                    vcall0(cpu, w, has_pending ? 0x10u : 0x0Cu);
                    if (had_focus) gcall2(cpu, FN_MENU_SET_FOCUSED_WIDGET, mem_r32(eng + ENG_OFF_MENU_MGR), w);
                } else if (st == 2u) {
                    uint32_t had_focus = 0;
                    w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, kSlotBtns[i]);
                    if (mem_r8(w + 0xE4u) != 0) had_focus = 1;
                    vcall0(cpu, w, 0x18); vcall0(cpu, w, 0x10);

                    w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, kAcceptBtns[i]);
                    if (mem_r8(w + 0xE4u) != 0) had_focus = 1;
                    vcall0(cpu, w, 0x18); vcall0(cpu, w, 0x10);

                    w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, kKickBtns[i]);
                    vcall0(cpu, w, 0x14);
                    vcall0(cpu, w, has_pending ? 0x10u : 0x0Cu);
                    if (had_focus) gcall2(cpu, FN_MENU_SET_FOCUSED_WIDGET, mem_r32(eng + ENG_OFF_MENU_MGR), w);
                    mem_w8(eng + 0x183Cu, (uint8_t)(mem_r8(eng + 0x183Cu) + 1u));
                } else {
                    w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, kKickBtns[i]);
                    vcall0(cpu, w, 0x18); vcall0(cpu, w, 0x10);
                    w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, kAcceptBtns[i]);
                    vcall0(cpu, w, 0x18); vcall0(cpu, w, 0x10);
                    w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, kSlotBtns[i]);
                    vcall0(cpu, w, 0x14);
                    vcall0(cpu, w, has_pending ? 0x10u : 0x0Cu);
                    if (st == 1u) set_widget_loc_text(cpu, w, loc, 0x5DED8046u);
                    else if (st != 3u) set_widget_loc_text(cpu, w, loc, 0x5DED8045u);
                }
            }
        } else {
            uint32_t local_idx = mem_r32(eng + 0x17A4u);
            for (uint32_t i = 0; i < 4u; i++) {
                uint32_t w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, kKickBtns[i]);
                vcall0(cpu, w, 0x18); vcall0(cpu, w, 0x10);
                w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, kSlotBtns[i]);
                if (i == local_idx) {
                    vcall0(cpu, w, 0x18); vcall0(cpu, w, 0x10);
                } else {
                    vcall0(cpu, w, 0x14); vcall0(cpu, w, 0x10);
                    uint32_t st = mem_r32(eng + 0x1840u + i * 4u);
                    if (st == 0u) set_widget_loc_text(cpu, w, loc, 0x5DED8045u);
                    else if (st == 1u) set_widget_loc_text(cpu, w, loc, 0x5DED8046u);
                    else set_widget_loc_text(cpu, w, loc, 0x5DED8049u);
                }
            }
        }

        uint32_t w2 = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 2);
        if (mem_r8(eng + 0x338u) != 0 && mem_r8(eng + 0x183Cu) > 1u &&
            has_pending == 0 && has_join_req == 0) {
            vcall0(cpu, w2, 0x0C);
        } else {
            vcall0(cpu, w2, 0x10);
        }
        break;
    }

    default:
        menu_port_refresh_page(cpu, eng, page, page_id);
        break;
    }

    return true;
}

bool decomp_engine_on_refresh_page_thunk(Cpu *cpu) {
    cpu->r[0] -= 4u;
    return decomp_engine_on_refresh_page(cpu);
}

/* ========================================================================= */
/*  0x1002A830: CgameEngine::OnPageUpdate(CMenuPage *) + thunk 0x10094F54    */
/* ========================================================================= */
static uint32_t check_field_empty_default(Cpu *cpu, uint32_t eng, uint32_t page, uint32_t item_id, uint32_t loc_id);

bool decomp_engine_on_page_update(Cpu *cpu) {
    uint32_t eng  = cpu->r[0];
    uint32_t page = cpu->r[1];

    uint32_t w_next = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x2F);
    if (w_next != 0) vcall0(cpu, w_next, 0x0C);

    uint32_t page_id = mem_r32(page + 0x1Cu);
    switch (page_id) {
    case 0x43E: { /* BT OBEX Send Init */
        if (menu_page_ticks(cpu, eng) != 8u) break;
        uint32_t obex = mem_r32(eng + 0x334u);
        if (obex != 0) vcall1(cpu, obex, 8, 3);
        mem_w32(eng + 0x334u, 0);

        uint32_t sp_save = cpu->r[13];
        cpu->r[13] -= 0x430u;
        uint32_t path2_va = cpu->r[13] + 0x000u; /* TBuf16<256> */
        uint32_t addr_va  = cpu->r[13] + 0x208u; /* TBTDevAddr */
        uint32_t path1_va = cpu->r[13] + 0x210u; /* TBuf16<256> */

        gcall2(cpu, IMP_TBUFBASE16_CTOR, path1_va, 0x100);
        gcall1(cpu, FN_VIEW_GET_APP_FULL_NAME, path1_va);
        obex = gcall3(cpu, FN_OBEX_SENDER_NEW_L, eng + 0x14u, eng + 0x10u, path1_va);
        mem_w32(eng + 0x334u, obex);

        uint32_t sel_entry = mem_r32(eng + 0x1818Cu);
        gcall2(cpu, IMP_TBTSOCKADDR_BTADDR, addr_va, mem_r32(sel_entry));
        uint32_t dev_info = mem_r32(mem_r32(eng + 0x1818Cu));
        gcall3(cpu, FN_OBEX_SENDER_CONNECT, mem_r32(eng + 0x334u), addr_va, dev_info + 0x28u);

        gcall2(cpu, IMP_TBUFBASE16_CTOR, path2_va, 0x100);
        gcall2(cpu, FN_VIEW_BUILD_APP_PATH, path2_va, STR_SIS_FILE_NAME);
        gcall2(cpu, FN_OBEX_SENDER_SEND_FILE, mem_r32(eng + 0x334u), path2_va);
        cpu->r[13] = sp_save;
        break;
    }

    case 0x3F4: { /* Hosting Lobby Wait */
        uint32_t t = menu_page_ticks(cpu, eng);
        if (t == 8u) {
            gcall1(cpu, FN_ENGINE_MP_HOST_GAME, eng);
        } else if (t == 0x20u) {
            menu_push_id(cpu, eng, 0x40D, 1);
        }
        break;
    }

    case 0x3E8: { /* Main Menu Attract-Mode Timeout */
        uint32_t view = mem_r32(eng + ENG_OFF_VIEW);
        int32_t elapsed = (int32_t)gcall1(cpu, FN_BACKLIGHT_GET_ELAPSED, mem_r32(view + 0x48u));
        if (elapsed <= 0x1E) break;
        uint32_t mon = mem_r32(mem_r32(eng + ENG_OFF_VIEW) + 0x40u);
        if (mem_r32(mon + 0x38u) == 0 && (int32_t)mem_r32(eng + 0x18B88u) > 1) break;
        mem_w32(eng + 0x18B88u, mem_r32(eng + 0x18B88u) + 1u);
        gcall2(cpu, FN_ENGINE_SET_STATE, eng, 0x13);
        break;
    }

    case 0x40D: { /* Host Lobby Client Timeouts */
        uint32_t now = gcall0(cpu, IMP_USER_TICK_COUNT);
        for (uint32_t i = 1; i <= 3u; i++) {
            uint32_t st = mem_r32(eng + 0x1840u + i * 4u);
            if (st == 2u) {
                uint32_t dt = now - mem_r32(eng + 0x16DCu + i * 4u);
                mem_w32(eng + 0x16F0u + i * 4u, dt);
                if (dt > 0x1B80u) {
                    gcall3(cpu, IMP_GC2_DISCONNECT_CLIENT, mem_r32(eng + 0x33Cu),
                           mem_r32(eng + 0x16BCu + i * 4u), 1);
                    mem_w32(eng + 0x1698u + i * 4u, 0);
                    mem_w32(eng + 0x16A8u + i * 4u, 0);
                    mem_w32(eng + 0x16BCu + i * 4u, 0xFFu);
                    mem_w32(eng + 0x1840u + i * 4u, 0);
                    mem_w32(eng + 0x16F0u + i * 4u, 0);
                    mem_w32(eng + 0x16DCu + i * 4u, 0);
                    gcall1(cpu, FN_MENU_REFRESH, mem_r32(eng + ENG_OFF_MENU_MGR));
                }
            } else if (st == 5u) {
                uint32_t dt = now - mem_r32(eng + 0x16DCu + i * 4u);
                mem_w32(eng + 0x16F0u + i * 4u, dt);
                if (dt > 0x1B80u) {
                    gcall3(cpu, FN_ENGINE_MP_ACCEPT_PLAYER, eng, i, 8);
                }
            }
        }
        break;
    }

    case 0x3F2:
    case 0x45A: { /* Joining / Waiting Connection Timeout */
        uint32_t now = gcall0(cpu, IMP_USER_TICK_COUNT);
        uint32_t dt = now - mem_r32(eng + 0x16ECu);
        mem_w32(eng + 0x1700u, dt);
        if (dt > 0x1E00u) {
            gcall1(cpu, FN_ENGINE_MP_DISCONNECT_ALL, eng);
            menu_clear_and_push_anim(cpu, eng, 0x452, 1);
        }
        break;
    }

    case 0x41A: { /* Arena Login Validation */
        uint32_t bad = check_field_empty_default(cpu, eng, page, 0x98, 0x5DED8202u);
        bad |= check_field_empty_default(cpu, eng, page, 0x99, 0x5DED8202u);

        uint32_t d_user = vcall0(cpu, gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x98), 0x3C);
        if (d_user != 0) bad |= gcall3(cpu, 0x1002BA9Cu, eng, d_user, 0);
        else bad = 0xFFFFFFFFu;

        uint32_t d_pass = vcall0(cpu, gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x99), 0x3C);
        if (d_pass != 0) bad |= gcall3(cpu, 0x1002BA9Cu, eng, d_pass, 1);
        else bad = 0xFFFFFFFFu;

        uint32_t w_login = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x9A);
        vcall0(cpu, w_login, (bad == 0) ? 0x0Cu : 0x10u);
        break;
    }

    case 0x41B: { /* Reg Step 1 Validation */
        uint32_t bad = check_field_empty_default(cpu, eng, page, 0x9C, 0x5DED8202u);
        bad |= check_field_empty_default(cpu, eng, page, 0x9D, 0x5DED8202u);
        bad |= check_field_empty_default(cpu, eng, page, 0x9E, 0x5DED8202u);
        uint32_t w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x2F);
        vcall0(cpu, w, (bad == 0) ? 0x0Cu : 0x10u);
        break;
    }

    case 0x41C: { /* Reg Step 2 Validation */
        uint32_t bad = check_field_empty_default(cpu, eng, page, 0x9F, 0x5DED8203u);
        bad |= check_field_empty_default(cpu, eng, page, 0xA2, 0x5DED8202u);
        uint32_t d_dob = vcall0(cpu, gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x9F), 0x3C);
        bad |= gcall2(cpu, 0x1002BB98u, eng, d_dob);
        bad |= gcall2(cpu, 0x1002BC30u, eng, d_dob);
        uint32_t d_email = vcall0(cpu, gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0xA2), 0x3C);
        bad |= gcall2(cpu, 0x1002BEC4u, eng, d_email);
        uint32_t w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x2F);
        if (bad != 0) vcall0(cpu, w, 0x10);
        break;
    }

    case 0x41D: { /* Reg Step 3 Validation */
        uint32_t bad = check_field_empty_default(cpu, eng, page, 0xA0, 0x5DED8202u);
        bad |= check_field_empty_default(cpu, eng, page, 0xA1, 0x5DED8202u);
        uint32_t w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x2F);
        if (bad != 0) vcall0(cpu, w, 0x10);
        break;
    }

    case 0x420: { /* Reg Step 4 Validation */
        uint32_t bad = check_field_empty_default(cpu, eng, page, 0xA4, 0x5DED8202u);
        bad |= check_field_empty_default(cpu, eng, page, 0xA5, 0x5DED8202u);
        bad |= check_field_empty_default(cpu, eng, page, 0xA6, 0x5DED8202u);

        uint32_t sp_save = cpu->r[13];
        cpu->r[13] -= 0x330u;
        uint32_t b_user = cpu->r[13] + 0x000u;
        uint32_t b_pw1  = cpu->r[13] + 0x108u;
        uint32_t b_pw2  = cpu->r[13] + 0x210u;

        gcall2(cpu, IMP_TBUFBASE16_CTOR, b_user, 0x80);
        append_ascii_to_tdes16(cpu, b_user, eng + 0x19B8u, 0x40);
        bad |= gcall3(cpu, 0x1002BA9Cu, eng, b_user, 0);

        gcall2(cpu, IMP_TBUFBASE16_CTOR, b_pw1, 0x80);
        gcall2(cpu, IMP_TBUFBASE16_CTOR, b_pw2, 0x80);
        append_ascii_to_tdes16(cpu, b_pw1, eng + 0x19F8u, 0x40);
        append_ascii_to_tdes16(cpu, b_pw2, eng + 0x1A38u, 0x40);
        bad |= gcall3(cpu, 0x1002BB74u, eng, b_pw1, b_pw2);
        bad |= gcall3(cpu, 0x1002BA9Cu, eng, b_pw1, 1);
        bad |= gcall3(cpu, 0x1002BA9Cu, eng, b_pw2, 1);
        cpu->r[13] = sp_save;

        uint32_t w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0xA3);
        vcall0(cpu, w, (bad == 0) ? 0x0Cu : 0x10u);
        break;
    }

    case 0x42B: { /* Online Connect Progress */
        if (menu_page_ticks(cpu, eng) == 10u) {
            vcall0(cpu, mem_r32(eng + ENG_OFF_ARENA_ONLINE), 8);
        }
        if (menu_page_ticks(cpu, eng) > 0xEC4u) {
            vcall0(cpu, mem_r32(eng + ENG_OFF_ARENA_ONLINE), 0x20);
            menu_clear_and_push_anim(cpu, eng, 0x450, 1);
        }
        break;
    }

    case 0x42A: { /* Online Login/Register Dispatch */
        if (menu_page_ticks(cpu, eng) != 5u) break;
        uint32_t op = mem_r32(eng + 0x1CF8u);
        uint32_t online = mem_r32(eng + ENG_OFF_ARENA_ONLINE);
        if (op == 1u) vcall1(cpu, online, 0x34, eng + 0x19B8u);
        else vcall1(cpu, online, 0x44, (op != 4u) ? 1u : 0u);
        break;
    }

    case 0x431: { /* Online Auth Step */
        if (menu_page_ticks(cpu, eng) != 5u) break;
        menu_clear_and_push_anim(cpu, eng, 0x432, 0);
        vcall0(cpu, mem_r32(eng + ENG_OFF_ARENA_ONLINE), 0x14);
        break;
    }

    case 0x433: { /* Online Rankings Branch */
        if (menu_page_ticks(cpu, eng) != 5u) break;
        uint32_t op = mem_r32(eng + 0x1CF8u);
        if (op == 2u) menu_push_id(cpu, eng, 0x42D, 0);
        else if (op == 3u) menu_push_id(cpu, eng, 0x42C, 0);
        break;
    }

    case 0x42C: { /* Submit High Scores (9 values) */
        if (menu_page_ticks(cpu, eng) != 10u) break;
        uint32_t online = mem_r32(eng + ENG_OFF_ARENA_ONLINE);
        uint32_t fn = mem_r32(mem_r32(online) + 0x24u);
        uint32_t sp_save = cpu->r[13];
        cpu->r[13] -= 0x18u;
        mem_w32(cpu->r[13] + 0x00u, mem_r32(eng + 0x0D784u));
        mem_w32(cpu->r[13] + 0x04u, mem_r32(eng + 0x0F37Cu));
        mem_w32(cpu->r[13] + 0x08u, mem_r32(eng + 0x10F74u));
        mem_w32(cpu->r[13] + 0x0Cu, mem_r32(eng + 0x12B6Cu));
        mem_w32(cpu->r[13] + 0x10u, mem_r32(eng + 0x14764u));
        mem_w32(cpu->r[13] + 0x14u, mem_r32(eng + 0x1635Cu));
        cpu->r[0] = online;
        cpu->r[1] = mem_r32(eng + 0x839Cu);
        cpu->r[2] = mem_r32(eng + 0x9F94u);
        cpu->r[3] = mem_r32(eng + 0xBB8Cu);
        recomp_call(cpu, fn);
        cpu->r[13] = sp_save;
        break;
    }

    case 0x449:
    case 0x44A:
        if (menu_page_ticks(cpu, eng) == 10u) {
            menu_clear_and_push_anim(cpu, eng, 0x42D, 0);
        }
        break;

    case 0x42D: { /* Download Rankings (9 TScoreRecord* pointers) */
        if (menu_page_ticks(cpu, eng) != 10u) break;
        uint32_t online = mem_r32(eng + ENG_OFF_ARENA_ONLINE);
        uint32_t fn = mem_r32(mem_r32(online) + 0x28u);
        uint32_t sp_save = cpu->r[13];
        cpu->r[13] -= 0x18u;
        mem_w32(cpu->r[13] + 0x00u, eng + 0x0D784u);
        mem_w32(cpu->r[13] + 0x04u, eng + 0x0F37Cu);
        mem_w32(cpu->r[13] + 0x08u, eng + 0x10F74u);
        mem_w32(cpu->r[13] + 0x0Cu, eng + 0x12B6Cu);
        mem_w32(cpu->r[13] + 0x10u, eng + 0x14764u);
        mem_w32(cpu->r[13] + 0x14u, eng + 0x1635Cu);
        cpu->r[0] = online;
        cpu->r[1] = eng + 0x839Cu;
        cpu->r[2] = eng + 0x9F94u;
        cpu->r[3] = eng + 0xBB8Cu;
        recomp_call(cpu, fn);
        cpu->r[13] = sp_save;
        break;
    }

    case 0x44B:
        gcall1(cpu, FN_ENGINE_SAVE_SETTINGS_L, eng);
        /* fall through */
    case 0x44C:
    case 0x450:
        if (menu_page_ticks(cpu, eng) == 10u) {
            vcall0(cpu, mem_r32(eng + ENG_OFF_ARENA_ONLINE), 0x18);
        }
        break;

    case 0x439:
        if (menu_page_ticks(cpu, eng) > 5u) {
            mem_w8(eng + 0x1CFCu, 0);
            vcall0(cpu, mem_r32(eng + ENG_OFF_ARENA_ONLINE), 0x20);
            menu_clear_and_push_anim(cpu, eng, 0x43A, 0);
        }
        break;

    case 0x438:
        if (menu_page_ticks(cpu, eng) > 5u) {
            int32_t op = (int32_t)mem_r32(eng + 0x1CF8u);
            if (op >= 2 && op <= 3) {
                menu_push_id(cpu, eng, 0x431, 0);
                vcall0(cpu, mem_r32(eng + ENG_OFF_ARENA_ONLINE), 0x10);
            } else if (op == 4) {
                mem_w8(eng + 0x1CFCu, 1);
                vcall0(cpu, mem_r32(eng + ENG_OFF_ARENA_ONLINE), 0x20);
                menu_clear_and_push_anim(cpu, eng, 0x43A, 0);
            }
        }
        break;

    case 0x434:
        if (menu_page_ticks(cpu, eng) > 5u) {
            vcall0(cpu, mem_r32(eng + ENG_OFF_ARENA_ONLINE), 0x1C);
            menu_clear_and_push_anim(cpu, eng, 0x435, 0);
        }
        break;

    case 0x435:
        if (menu_page_ticks(cpu, eng) > 5u) {
            vcall0(cpu, mem_r32(eng + ENG_OFF_ARENA_ONLINE), 0x20);
            menu_clear_and_push_anim(cpu, eng, 0x43A, 0);
        }
        break;

    case 0x43A:
        if (menu_page_ticks(cpu, eng) > 5u) {
            uint32_t op = mem_r32(eng + 0x1CF8u);
            if (op == 4u) {
                menu_clear_and_push_anim(cpu, eng, mem_r8(eng + 0x1CFCu) ? 0x43Bu : 0x43Cu, 1);
            } else if (op == 2u || op == 3u) {
                menu_clear_and_push_anim(cpu, eng, mem_r8(eng + 0x1CFCu) ? 0x413u : 0x44Fu, 1);
            } else {
                menu_clear_and_push_anim(cpu, eng, 0x3E8, 1);
            }
        }
        break;

    case 0x460:
        if (menu_page_ticks(cpu, eng) > 0x28u) {
            gcall2(cpu, FN_MENU_POP_PAGE, mem_r32(eng + ENG_OFF_MENU_MGR), 0);
        }
        break;

    case 0x444:
    case 0x456:
    case 0x461:
        if (menu_page_ticks(cpu, eng) > 0x28u) {
            menu_clear_and_push_anim(cpu, eng, 0x3E8, 1);
        }
        break;

    case 0x441:
        if (menu_page_ticks(cpu, eng) > 0x50u) {
            menu_clear_and_push_anim(cpu, eng, 0x3E8, 1);
        }
        break;

    default:
        break;
    }

    return true;
}

bool decomp_engine_on_page_update_thunk(Cpu *cpu) {
    cpu->r[0] -= 4u;
    return decomp_engine_on_page_update(cpu);
}

/* ========================================================================= */
/*  0x1002BA24: CgameEngine::IsFieldEmptyOrDefault(page, item_id, loc_id)    */
/* ========================================================================= */
static uint32_t check_field_empty_default(Cpu *cpu, uint32_t eng, uint32_t page, uint32_t item_id, uint32_t loc_id) {
    (void)eng;
    uint32_t w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, item_id);
    uint32_t field_des = vcall0(cpu, w, 0x3C);
    uint32_t loc = gcall0(cpu, FN_LOC_INSTANCE);
    uint32_t def_des = gcall2(cpu, FN_LOC_GET_STR, loc, loc_id);
    if (!def_des || !field_des) return 0xFFFFFFFFu;
    if (gcall2(cpu, IMP_TDESC16_COMPARE, field_des, def_des) == 0) return 0xFFFFFFFFu;
    if ((mem_r32(field_des) & 0x0FFFFFFFu) == 0) return 0xFFFFFFFFu;
    return 0;
}

bool decomp_engine_is_field_empty_or_default(Cpu *cpu) {
    cpu->r[0] = check_field_empty_default(cpu, cpu->r[0], cpu->r[1], cpu->r[2], cpu->r[3]);
    return true;
}

/* ========================================================================= */
/*  0x1002BA9C: CgameEngine::ValidateArenaCred(des, is_password)             */
/* ========================================================================= */
bool decomp_engine_validate_arena_cred(Cpu *cpu) {
    uint32_t des = cpu->r[1];
    uint32_t is_pass = cpu->r[2];
    int32_t len = (int32_t)(mem_r32(des) & 0x0FFFFFFFu);
    if (len <= 3 || len > 15) {
        cpu->r[0] = 1;
        return true;
    }
    if (is_pass != 0) {
        for (int32_t i = 0; i < len; i++) {
            uint8_t ch = mem_r8(gcall2(cpu, IMP_TDESC16_ATC, des, (uint32_t)i));
            if ((uint8_t)(ch - 0x21u) > 0x5Du) {
                cpu->r[0] = 0xFFFFFFFFu;
                return true;
            }
        }
    } else {
        for (int32_t i = 0; i < len; i++) {
            uint8_t ch = mem_r8(gcall2(cpu, IMP_TDESC16_ATC, des, (uint32_t)i));
            bool ok = ((uint8_t)(ch - 'A') <= 25u) ||
                      ((uint8_t)(ch - 'a') <= 25u) ||
                      ((uint8_t)(ch - '0') <= 9u) ||
                      (ch == '_');
            if (!ok) {
                cpu->r[0] = 0xFFFFFFFFu;
                return true;
            }
        }
    }
    cpu->r[0] = 0;
    return true;
}

/* ========================================================================= */
/*  0x1002BB74: CgameEngine::ValidatePasswordsMatch(des1, des2)              */
/* ========================================================================= */
bool decomp_engine_validate_passwords_match(Cpu *cpu) {
    uint32_t cmp = gcall2(cpu, IMP_TDESC16_COMPARE, cpu->r[1], cpu->r[2]);
    cpu->r[0] = (cmp == 0) ? 0u : 0xFFFFFFFFu;
    return true;
}

/* ========================================================================= */
/*  0x1002BC8C: CgameEngine::ParseDobDDMMYYYY(TDateTime *out, des)           */
/* ========================================================================= */
static uint32_t parse_dob_ddmmyyyy(Cpu *cpu, uint32_t dt_out, uint32_t des) {
    char yr_s[5], mo_s[3], dy_s[3];
    for (int i = 0; i < 4; i++) yr_s[i] = (char)mem_r8(gcall2(cpu, IMP_TDESC16_ATC, des, (uint32_t)(6 + i)));
    yr_s[4] = 0;
    mo_s[0] = (char)mem_r8(gcall2(cpu, IMP_TDESC16_ATC, des, 3));
    mo_s[1] = (char)mem_r8(gcall2(cpu, IMP_TDESC16_ATC, des, 4));
    mo_s[2] = 0;
    dy_s[0] = (char)mem_r8(gcall2(cpu, IMP_TDESC16_ATC, des, 0));
    dy_s[1] = (char)mem_r8(gcall2(cpu, IMP_TDESC16_ATC, des, 1));
    dy_s[2] = 0;

    int32_t yr = simple_atoi(yr_s);
    int32_t mo = simple_atoi(mo_s) - 1;
    int32_t dy = simple_atoi(dy_s) - 1;

    uint32_t sp_save = cpu->r[13];
    cpu->r[13] -= 0x10u;
    mem_w32(cpu->r[13] + 0x00u, 0);
    mem_w32(cpu->r[13] + 0x04u, 0);
    mem_w32(cpu->r[13] + 0x08u, 0);
    mem_w32(cpu->r[13] + 0x0Cu, 0);
    cpu->r[0] = dt_out;
    cpu->r[1] = (uint32_t)yr;
    cpu->r[2] = (uint32_t)mo;
    cpu->r[3] = (uint32_t)dy;
    recomp_call(cpu, IMP_TDATETIME_SET);
    uint32_t err = cpu->r[0];
    cpu->r[13] = sp_save;
    return (err == 0) ? 0u : 0xFFFFFFFFu;
}

bool decomp_engine_parse_dob_ddmmyyyy(Cpu *cpu) {
    cpu->r[0] = parse_dob_ddmmyyyy(cpu, cpu->r[1], cpu->r[2]);
    return true;
}

/* ========================================================================= */
/*  0x1002BB98: CgameEngine::ValidateDobNotFuture(des)                       */
/* ========================================================================= */
bool decomp_engine_validate_dob_not_future(Cpu *cpu) {
    uint32_t des = cpu->r[1];
    uint32_t sp_save = cpu->r[13];
    cpu->r[13] -= 0x40u;
    uint32_t now_t  = cpu->r[13] + 0x00u; /* TTime (8 bytes) */
    uint32_t now_dt = cpu->r[13] + 0x08u; /* TDateTime (28 bytes) */
    uint32_t dob_dt = cpu->r[13] + 0x24u; /* TDateTime (28 bytes) */

    uint32_t err = parse_dob_ddmmyyyy(cpu, dob_dt, des);
    if (err == 0) {
        gcall1(cpu, IMP_TTIME_HOMETIME, now_t);
        gcall2(cpu, IMP_TTIME_DATETIME, now_dt, now_t);
        int32_t dy = (int32_t)mem_r32(dob_dt + 0), ny = (int32_t)mem_r32(now_dt + 0);
        int32_t dm = (int32_t)mem_r32(dob_dt + 4), nm = (int32_t)mem_r32(now_dt + 4);
        int32_t dd = (int32_t)mem_r32(dob_dt + 8), nd = (int32_t)mem_r32(now_dt + 8);
        if (dy > ny || (dy == ny && dm > nm) || (dy == ny && dm == nm && dd > nd)) {
            err = 0xFFFFFFFFu;
        }
    }
    cpu->r[13] = sp_save;
    cpu->r[0] = err;
    return true;
}

/* ========================================================================= */
/*  0x1002BC30: CgameEngine::ValidateDobMinAge(des)                          */
/* ========================================================================= */
bool decomp_engine_validate_dob_min_age(Cpu *cpu) {
    uint32_t des = cpu->r[1];
    uint32_t sp_save = cpu->r[13];
    cpu->r[13] -= 0x2Cu;
    uint32_t dob_t  = cpu->r[13] + 0x00u; /* TTime (8 bytes) */
    uint32_t now_t  = cpu->r[13] + 0x08u; /* TTime (8 bytes) */
    uint32_t dob_dt = cpu->r[13] + 0x10u; /* TDateTime (28 bytes) */

    uint32_t err = parse_dob_ddmmyyyy(cpu, dob_dt, des);
    if (err == 0) {
        gcall1(cpu, IMP_TTIME_HOMETIME, now_t);
        gcall2(cpu, IMP_TTIME_CTOR_DATETIME, dob_t, dob_dt);
        int32_t years = (int32_t)gcall3(cpu, IMP_TTIME_YEARS_FROM, now_t,
                                        mem_r32(dob_t), mem_r32(dob_t + 4u));
        if (years <= 15) err = 0xFFFFFFFFu;
    }
    cpu->r[13] = sp_save;
    cpu->r[0] = err;
    return true;
}

/* ========================================================================= */
/*  0x1002BEC4: CgameEngine::ValidateEmail(des)                              */
/* ========================================================================= */
bool decomp_engine_validate_email(Cpu *cpu) {
    uint32_t des = cpu->r[1];
    int32_t m = (int32_t)gcall2(cpu, IMP_TDESC16_MATCH, des, STR_EMAIL_PATTERN_DES);
    uint32_t res = (m == -1) ? 0xFFFFFFFFu : 0u;
    if (m != -1) {
        int32_t first = (int32_t)gcall2(cpu, IMP_TDESC16_LOCATE, des, '@');
        if (first != -1) {
            int32_t last = (int32_t)gcall2(cpu, IMP_TDESC16_LOCATE_REV, des, '@');
            if (last != -1 && first != last) res = 0xFFFFFFFFu;
        }
    }
    cpu->r[0] = res;
    return true;
}

/* ========================================================================= */
/*  0x1002BF30..0x1002C397: BT OBEX / SIS Repacker UI Callbacks + 11 Thunks  */
/* ========================================================================= */
bool decomp_engine_obex_on_error(Cpu *cpu) {
    menu_push_id(cpu, cpu->r[0], 0x43F, 1);
    return true;
}
bool decomp_engine_obex_on_error_thunk(Cpu *cpu) {
    cpu->r[0] -= 0x10u;
    return decomp_engine_obex_on_error(cpu);
}

bool decomp_engine_obex_on_progress(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    int32_t idx  = (int32_t)cpu->r[1];
    int32_t tot  = (int32_t)cpu->r[2];

    uint32_t pg = gcall2(cpu, FN_MENU_FIND_PAGE, mem_r32(eng + ENG_OFF_MENU_MGR), 0x440);
    uint32_t w  = gcall2(cpu, FN_PAGE_FIND_ITEM, pg, 0xAA);
    int32_t step = (tot != 0) ? (0x400 / tot) : 0;
    int32_t cur = idx + 1;
    gcall2(cpu, FN_PROGRESS_SET_VALUE, w, (uint32_t)((cur * step) << 12));
    mem_w32(w + 0x258u, 1);

    uint32_t sp_save = cpu->r[13];
    cpu->r[13] -= 0x410u;
    uint32_t tptr_va = cpu->r[13] + 0x00u;
    uint32_t buf_va  = cpu->r[13] + 0x08u;
    gcall2(cpu, IMP_TBUFBASE16_CTOR, buf_va, 0x200);
    gcall2(cpu, IMP_TDES16_APPEND_NUM, buf_va, (uint32_t)cur);
    gcall2(cpu, IMP_TPTRC16_CTOR_PTR, tptr_va, STR_SLASH_SEP);
    gcall2(cpu, IMP_TDES16_APPEND_DES, buf_va, tptr_va);
    gcall2(cpu, IMP_TDES16_APPEND_NUM, buf_va, (uint32_t)tot);
    vcall1(cpu, eng + 0x14u, 8, buf_va);
    cpu->r[13] = sp_save;
    return true;
}
bool decomp_engine_obex_on_progress_thunk(Cpu *cpu) {
    cpu->r[0] -= 0x10u;
    return decomp_engine_obex_on_progress(cpu);
}

bool decomp_engine_obex_noop(Cpu *cpu) {
    (void)cpu;
    return true;
}
bool decomp_engine_obex_noop_thunk(Cpu *cpu) {
    cpu->r[0] -= 0x10u;
    return decomp_engine_obex_noop(cpu);
}

bool decomp_engine_obex_on_disconnected(Cpu *cpu) {
    menu_clear_and_push_anim(cpu, cpu->r[0], 0x43F, 1);
    return true;
}
bool decomp_engine_obex_on_disconnected_thunk(Cpu *cpu) {
    cpu->r[0] -= 0x10u;
    return decomp_engine_obex_on_disconnected(cpu);
}

bool decomp_engine_obex_on_connected(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    gcall1(cpu, IMP_BUILTIN_DELETE, mem_r32(eng + 0x330u));
    mem_w32(eng + 0x330u, 0);
    if (mem_r8(eng + 0x32Eu) == 0) {
        uint32_t loc = gcall0(cpu, FN_LOC_INSTANCE);
        uint32_t str = gcall2(cpu, FN_LOC_GET_STR, loc, 0x5DED8275u);
        vcall1(cpu, eng + 0x14u, 8, str);
    }
    return true;
}
bool decomp_engine_obex_on_connected_thunk(Cpu *cpu) {
    cpu->r[0] -= 0x10u;
    return decomp_engine_obex_on_connected(cpu);
}

bool decomp_engine_obex_on_send_error(Cpu *cpu) {
    menu_clear_and_push_anim(cpu, cpu->r[0], 0x43F, 1);
    return true;
}
bool decomp_engine_obex_on_send_error_thunk(Cpu *cpu) {
    cpu->r[0] -= 0x10u;
    return decomp_engine_obex_on_send_error(cpu);
}

bool decomp_engine_obex_on_sending(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    uint32_t msg = cpu->r[1];
    menu_clear_and_push_anim(cpu, eng, 0x440, 1);
    vcall1(cpu, eng + 0x14u, 8, msg);
    return true;
}
bool decomp_engine_obex_on_sending_thunk(Cpu *cpu) {
    cpu->r[0] -= 0x10u;
    return decomp_engine_obex_on_sending(cpu);
}

bool decomp_engine_obex_on_send_complete(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    if (mem_r8(eng + 0x32Eu) != 0) {
        mem_w8(eng + 0x32Eu, 0);
        uint32_t pg = gcall2(cpu, FN_MENU_FIND_PAGE, mem_r32(eng + ENG_OFF_MENU_MGR), 0x440);
        uint32_t w  = gcall2(cpu, FN_PAGE_FIND_ITEM, pg, 0xAC);
        uint32_t loc = gcall0(cpu, FN_LOC_INSTANCE);
        uint32_t str = gcall2(cpu, FN_LOC_GET_STR, loc, 0x5DED8276u);
        gcall2(cpu, FN_TEXT_SET_TDESC, w, str);

        uint32_t sp_save = cpu->r[13];
        cpu->r[13] -= 8u;
        uint32_t tptr_va = cpu->r[13];
        gcall2(cpu, IMP_TPTRC16_CTOR_PTR, tptr_va, STR_SIS_NEXT_NAME);
        gcall2(cpu, FN_OBEX_SENDER_SEND_NEXT, mem_r32(eng + 0x334u), tptr_va);
        cpu->r[13] = sp_save;
    } else {
        menu_clear_and_push_anim(cpu, eng, 0x441, 1);
    }
    return true;
}
bool decomp_engine_obex_on_send_complete_thunk(Cpu *cpu) {
    cpu->r[0] -= 0x10u;
    return decomp_engine_obex_on_send_complete(cpu);
}

bool decomp_engine_sis_log_msg(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    uint32_t msg = cpu->r[1];
    vcall2(cpu, eng + 0x14u, 0x0C, msg, STR_EMPTY_DES);
    return true;
}
bool decomp_engine_sis_log_msg_thunk(Cpu *cpu) {
    cpu->r[0] -= 0x14u;
    return decomp_engine_sis_log_msg(cpu);
}

bool decomp_engine_sis_log_num(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    uint32_t msg = cpu->r[1];
    uint32_t num = cpu->r[2];

    uint32_t sp_save = cpu->r[13];
    cpu->r[13] -= 0x18u;
    uint32_t buf_va = cpu->r[13];
    gcall2(cpu, IMP_TBUFBASE16_CTOR, buf_va, 8);
    gcall2(cpu, IMP_TDES16_NUM, buf_va, num);
    vcall2(cpu, eng + 0x14u, 0x0C, msg, buf_va);
    cpu->r[13] = sp_save;
    return true;
}
bool decomp_engine_sis_log_num_thunk(Cpu *cpu) {
    cpu->r[0] -= 0x14u;
    return decomp_engine_sis_log_num(cpu);
}

bool decomp_engine_sis_set_status(Cpu *cpu) {
    uint32_t eng  = cpu->r[0];
    uint32_t des1 = cpu->r[1];
    uint32_t des2 = cpu->r[2];

    uint32_t pg = gcall2(cpu, FN_MENU_FIND_PAGE, mem_r32(eng + ENG_OFF_MENU_MGR), 0x440);
    uint32_t w  = gcall2(cpu, FN_PAGE_FIND_ITEM, pg, 0xAB);
    gcall1(cpu, IMP_BUILTIN_DELETE, mem_r32(eng + 0x330u));

    uint32_t len = (mem_r32(des1) & 0x0FFFFFFFu) + (mem_r32(des2) & 0x0FFFFFFFu);
    uint32_t hbuf = gcall1(cpu, IMP_HBUFC16_NEW_L, len);
    mem_w32(eng + 0x330u, hbuf);

    uint32_t sp_save = cpu->r[13];
    cpu->r[13] -= 0x0Cu;
    uint32_t tptr_va = cpu->r[13];
    gcall2(cpu, IMP_HBUFC16_DES, tptr_va, hbuf);
    gcall2(cpu, IMP_TDES16_APPEND_DES, tptr_va, des1);
    gcall2(cpu, IMP_HBUFC16_DES, tptr_va, mem_r32(eng + 0x330u));
    gcall2(cpu, IMP_TDES16_APPEND_DES, tptr_va, des2);
    cpu->r[13] = sp_save;

    vcall1(cpu, w, 0x40, mem_r32(eng + 0x330u));
    return true;
}
bool decomp_engine_sis_set_status_thunk(Cpu *cpu) {
    cpu->r[0] -= 0x14u;
    return decomp_engine_sis_set_status(cpu);
}
