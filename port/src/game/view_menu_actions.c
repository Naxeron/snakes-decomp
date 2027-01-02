/*
 * Clean-room C decompilation of Snakes (6r45_1.app) Menu Button & Page-Enter
 * Callbacks (CgameEngine::OnButtonPressed 0x10024BE8, OnPageEnter 0x10027A00,
 * plus MI thunks 0x10094F34, 0x10094F44 — 4 entries, 4,025 ARM insns).
 */
#include "view.h"
#include "engine.h"
#include "../ui/menu_port_options.h"
#include "../runtime/mem.h"
#include "../runtime/hle.h"
#include "../runtime/i18n.h"

#include <string.h>

extern void recomp_call(Cpu *cpu, uint32_t addr);

/* ================= Imported Symbian Stubs ================= */
#define IMP_TBUFBASE16_CTOR             0x10092E0Cu
#define IMP_MEM_FILLZ                   0x10092E2Cu
#define IMP_TDES16_SET_LENGTH           0x10092ECCu
#define IMP_TDES16_APPEND_CHAR          0x10092EDCu
#define IMP_TDESC16_ATC                 0x10092EECu
#define IMP_TDES16_COPY                 0x10092F0Cu
#define IMP_TPTRC16_CTOR_PTR            0x1009312Cu
#define IMP_TDES16_PTRZ                 0x1009321Cu
#define IMP_TPTR16_CTOR_PTR             0x1009339Cu

/* ================= Internal Guest Call Targets ================= */
#define FN_ENGINE_APPLY_AUDIO           0x1000B408u
#define FN_ENGINE_BT_RESTORE_SAVED      0x1000BEC4u
#define FN_ENGINE_BT_SET_NAME           0x1000BEE8u
#define FN_ENGINE_BT_IS_POWER_ON        0x1000BF44u
#define FN_ENGINE_BT_SET_POWER          0x1000BFACu
#define FN_ENGINE_MP_OPEN_HOST_LOBBY    0x1000DA48u
#define FN_ENGINE_MP_JOIN_GAME          0x1000DCB4u
#define FN_ENGINE_MP_CONNECT_DEVICE     0x1000DDB4u
#define FN_ENGINE_MP_DECLARE_PLAYERS    0x1000DE9Cu
#define FN_ENGINE_MP_START_DISCOVERY    0x1000E040u
#define FN_ENGINE_MP_STOP_DISCOVERY     0x1000E1ACu
#define FN_ENGINE_MP_DISCONNECT_ALL     0x1000E544u
#define FN_ENGINE_MP_REENTER_LOBBY      0x1000E7E0u
#define FN_ENGINE_MP_REQUEST_ENDGAME    0x1000E7FCu
#define FN_ENGINE_MP_CONTINUE_GAME      0x1000E820u
#define FN_ENGINE_MP_WELCOME_ALL        0x1000EBA0u
#define FN_ENGINE_MP_START_GAME         0x1000ECDCu
#define FN_ENGINE_MP_ACCEPT_PLAYER      0x1000EEA0u
#define FN_ENGINE_MP_KICK_PLAYER        0x1000EEF8u
#define FN_ENGINE_BT_FREE_SEARCHER      0x1001050Cu
#define FN_ENGINE_MP_START_CONNECT      0x10010544u
#define FN_ENGINE_RESET_SNAKES_VIEW     0x100132E4u
#define FN_ENGINE_RESUME_FROM_MENU      0x10014020u
#define FN_ENGINE_SET_STATE             0x10014114u
#define FN_ENGINE_RESET_HIGHSCORES      0x1001FEB8u
#define FN_ENGINE_RETURN_TO_MAIN_MENU   0x1001FF30u
#define FN_ENGINE_INIT_DEFAULT_KEYS     0x10020488u
#define FN_ENGINE_REBIND_KEY            0x100205D0u
#define FN_ENGINE_SAVE_SETTINGS_L       0x10020948u
#define FN_ENGINE_DELETE_SAVED_GAME     0x10020B80u
#define FN_ENGINE_RESET_ALL_DATA        0x10020B94u
#define FN_ENGINE_LOAD_GAME_STATE       0x10020E1Cu
#define FN_ENGINE_HAS_SAVED_GAME        0x10020F40u
#define FN_ENGINE_BUILD_MENU_BG         0x1002198Cu
#define FN_VALIDATE_ARENA_CRED          0x1002BA9Cu
#define FN_VALIDATE_PASSWORDS_MATCH     0x1002BB74u
#define FN_VALIDATE_DOB_FORMAT          0x1002BB98u
#define FN_VALIDATE_DOB_AGE             0x1002BC30u
#define FN_VALIDATE_EMAIL               0x1002BEC4u
#define FN_LISTBOX_GET_SELECTED         0x1004BC04u
#define FN_MENU_FOCUS_ITEM              0x1004FFB8u
#define FN_MENU_PUSH_PAGE               0x100500B8u
#define FN_MENU_FIND_PAGE               0x100501E8u
#define FN_MENU_POP_PAGE                0x1005021Cu
#define FN_MENU_REFRESH                 0x10050364u
#define FN_MENU_CLEAR_STACK             0x100503D0u
#define FN_MENU_POP_TO_PAGE             0x10050498u
#define FN_MENU_IS_PAGE_ON_STACK        0x1005057Cu
#define FN_MENU_IS_TOP_PAGE             0x10050638u
#define FN_MENU_UNWIND_TO_PAGE          0x10050674u
#define FN_MENU_SET_FOCUSED_WIDGET      0x10050734u
#define FN_PAGE_FIND_ITEM               0x10052878u
#define FN_SLIDER_GET_VALUE             0x100667ECu
#define FN_PROGRESS_SET_VALUE           0x100676B0u
#define FN_TEXT_SET_WSTR                0x10067E84u
#define FN_SCORE_RECORD_RESET           0x1007DAD8u
#define FN_LOC_INSTANCE                 0x1008D4C8u
#define FN_LOC_GET_STR                  0x1008D7F4u
#define FN_LOC_FORMAT_STR               0x1008D81Cu
#define FN_MIXER_SET_MASTER_VOL         0x1008F170u
#define FN_MIXER_PLAY_GROOVE            0x1008F4B0u
#define FN_MIXER_STOP_GROOVE            0x10090A20u
#define FN_DEBUG_LOG                    0x100950ECu

#define STR_DBG_CONTINUE_PAUSED         0x10097D88u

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

static inline void menu_push_by_id(Cpu *cpu, uint32_t eng, uint32_t page_id) {
    uint32_t mgr = mem_r32(eng + ENG_OFF_MENU_MGR);
    uint32_t pg = gcall2(cpu, FN_MENU_FIND_PAGE, mgr, page_id);
    gcall3(cpu, FN_MENU_PUSH_PAGE, mgr, pg, 1);
}

static inline void menu_clear_and_push(Cpu *cpu, uint32_t eng, uint32_t page_id) {
    uint32_t mgr = mem_r32(eng + ENG_OFF_MENU_MGR);
    gcall2(cpu, FN_MENU_CLEAR_STACK, mgr, 0);
    uint32_t pg = gcall2(cpu, FN_MENU_FIND_PAGE, mgr, page_id);
    gcall3(cpu, FN_MENU_PUSH_PAGE, mgr, pg, 1);
}

static inline void menu_pop(Cpu *cpu, uint32_t eng) {
    uint32_t mgr = mem_r32(eng + ENG_OFF_MENU_MGR);
    gcall2(cpu, FN_MENU_POP_PAGE, mgr, 0);
}

static inline void menu_refresh(Cpu *cpu, uint32_t eng) {
    uint32_t mgr = mem_r32(eng + ENG_OFF_MENU_MGR);
    gcall1(cpu, FN_MENU_REFRESH, mgr);
}

static inline void online_save_creds(Cpu *cpu, uint32_t eng) {
    uint32_t online = mem_r32(eng + ENG_OFF_ARENA_ONLINE);
    vcall1(cpu, online, 0x3C, eng + 0x19B8u);
}

static inline void copy_tdesc16_to_ascii(Cpu *cpu, uint32_t desc, uint32_t dst_va, int32_t max_chars) {
    int32_t len = (int32_t)(mem_r32(desc) & 0x0FFFFFFFu);
    if (len >= max_chars) len = max_chars;
    for (int32_t i = 0; i < len; i++) {
        uint32_t ch_ptr = gcall2(cpu, IMP_TDESC16_ATC, desc, (uint32_t)i);
        mem_w8(dst_va + (uint32_t)i, mem_r8(ch_ptr));
    }
    mem_w8(dst_va + (uint32_t)len, 0);
}

static inline void copy_wstr_guest(uint32_t dst_va, uint32_t src_va) {
    if (!src_va || !dst_va) return;
    for (;;) {
        uint16_t ch = mem_r16(src_va);
        mem_w16(dst_va, ch);
        src_va += 2;
        dst_va += 2;
        if (ch == 0) break;
    }
}

static inline bool is_active_mp_session(uint32_t eng) {
    uint8_t mode = mem_r8(eng + ENG_OFF_GAME_MODE);
    if (mode == 0 || mode == 1) return false;
    if (mem_r32(eng + ENG_OFF_PREV_STATE) == 0x11u) return false;
    return true;
}

static inline int32_t fx12_trunc_to_int(int32_t v) {
    if (v < 0) return ((v - 1) >> 12) + 1;
    return v >> 12;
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

/* ========================================================================= */
/*  0x10024BE8: CgameEngine::OnButtonPressed(CMenuPage *, CMenuItem *)       */
/*  0x10094F34: MI thunk (r0 -= 4 -> 0x10024BE8)                             */
/* ========================================================================= */
bool decomp_engine_on_button_pressed(Cpu *cpu) {
    uint32_t eng  = cpu->r[0];
    uint32_t page = cpu->r[1];
    uint32_t item = cpu->r[2];

    uint32_t page_id = mem_r32(page + 0x1Cu);
    uint32_t item_id = mem_r32(item + 0x1Cu);

    if (menu_port_handle_action(cpu, eng, page, item, page_id, item_id)) {
        cpu->r[0] = 1;
        return true;
    }

    switch (page_id) {
    case 0x3E8: /* Main Menu */
        switch (item_id) {
        case 2:    menu_push_by_id(cpu, eng, 0x3E9); break;
        case 0x0F:
            mem_w32(eng + 0x1818Cu, 0);
            gcall2(cpu, FN_MENU_CLEAR_STACK, mem_r32(eng + ENG_OFF_MENU_MGR), 0);
            gcall1(cpu, FN_ENGINE_MP_START_CONNECT, eng);
            break;
        case 5:    menu_push_by_id(cpu, eng, 0x411); break;
        case 3:    menu_push_by_id(cpu, eng, 0x3EA); break;
        case 0x6D: menu_push_by_id(cpu, eng, 0x419); break;
        case 1:
        case 6:    menu_push_by_id(cpu, eng, 0x445); break;
        default: break;
        }
        if ((gcall2(cpu, FN_MENU_IS_TOP_PAGE, mem_r32(eng + ENG_OFF_MENU_MGR), 0x3E8) & 0xFFu) == 0) {
            mem_w32(eng + 0x18B88u, 0);
        }
        break;

    case 0x445: /* Exit Confirm */
        if (item_id == 0x0A) gcall2(cpu, FN_ENGINE_SET_STATE, eng, 0x17);
        else if (item_id == 1 || item_id == 0x0B) menu_pop(cpu, eng);
        break;

    case 0x3E9: /* Play Menu */
        switch (item_id) {
        case 0x18: menu_push_by_id(cpu, eng, 0x407); break;
        case 0x17:
            mem_w8(eng + 0x322u, 0);
            menu_push_by_id(cpu, eng, 0x408);
            break;
        case 0x2E: menu_push_by_id(cpu, eng, 0x3FB); break;
        case 1:
        case 7:    menu_pop(cpu, eng); break;
        default: break;
        }
        break;

    case 0x411: /* N-Gage Arena Menu */
        switch (item_id) {
        case 1:
        case 7:    menu_clear_and_push(cpu, eng, 0x3E8); break;
        case 0x9A: menu_push_by_id(cpu, eng, 0x412); break;
        case 0x58: menu_push_by_id(cpu, eng, 0x413); break;
        case 0x5D: menu_push_by_id(cpu, eng, 0x415); break;
        default: break;
        }
        break;

    case 0x412: /* Arena Account */
        if (item_id == 1 || item_id == 7) menu_pop(cpu, eng);
        else if (item_id == 0x96) menu_push_by_id(cpu, eng, 0x41A);
        else if (item_id == 0x97) menu_push_by_id(cpu, eng, 0x418);
        break;

    case 0x41A: /* Arena Login */
        if (item_id == 1) {
            menu_pop(cpu, eng);
        } else if (item_id == 7) {
            online_save_creds(cpu, eng);
            menu_pop(cpu, eng);
        } else if (item_id == 0x98) {
            uint32_t desc = vcall0(cpu, item, 0x3C);
            copy_tdesc16_to_ascii(cpu, desc, eng + 0x19B8u, 0x3F);
            uint32_t desc2 = vcall0(cpu, item, 0x3C);
            if (gcall3(cpu, FN_VALIDATE_ARENA_CRED, eng, desc2, 0) != 0) {
                menu_push_by_id(cpu, eng, 0x422);
            }
            uint32_t w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x9B);
            vcall0(cpu, w, 0x0C);
        } else if (item_id == 0x99) {
            uint32_t desc = vcall0(cpu, item, 0x3C);
            copy_tdesc16_to_ascii(cpu, desc, eng + 0x19F8u, 0x3F);
            uint32_t desc2 = vcall0(cpu, item, 0x3C);
            if (gcall3(cpu, FN_VALIDATE_ARENA_CRED, eng, desc2, 1) != 0) {
                menu_push_by_id(cpu, eng, 0x423);
            }
            uint32_t w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x9B);
            vcall0(cpu, w, 0x0C);
        } else if (item_id == 0x9B) {
            online_save_creds(cpu, eng);
            gcall1(cpu, FN_ENGINE_SAVE_SETTINGS_L, eng);
            uint32_t w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x9B);
            vcall0(cpu, w, 0x10);
        } else if (item_id == 0x9A) {
            online_save_creds(cpu, eng);
            mem_w32(eng + 0x1CF8u, 4);
            menu_push_by_id(cpu, eng, 0x427);
            mem_w8(eng + 0x1CFCu, 0);
        }
        break;

    case 0x418: /* Create Account Confirm */
        if (item_id == 0x0A) menu_push_by_id(cpu, eng, 0x41B);
        else if (item_id == 1 || item_id == 0x0B) menu_pop(cpu, eng);
        break;

    case 0x41B: /* Arena Registration Step 1 */
        if (item_id == 1 || item_id == 0x30) {
            menu_pop(cpu, eng);
        } else if (item_id == 0x9C) {
            uint32_t desc = vcall0(cpu, item, 0x3C);
            copy_tdesc16_to_ascii(cpu, desc, eng + 0x1AB8u, 0x3F);
        } else if (item_id == 0x9D) {
            uint32_t desc = vcall0(cpu, item, 0x3C);
            copy_tdesc16_to_ascii(cpu, desc, eng + 0x1AF8u, 0x3F);
        } else if (item_id == 0x9E) {
            uint32_t desc = vcall0(cpu, item, 0x3C);
            copy_tdesc16_to_ascii(cpu, desc, eng + 0x1B38u, 0x3F);
        } else if (item_id == 0x2F) {
            online_save_creds(cpu, eng);
            menu_push_by_id(cpu, eng, 0x41C);
        }
        break;

    case 0x41C: /* Arena Registration Step 2 */
        if (item_id == 1 || item_id == 0x30) {
            menu_pop(cpu, eng);
        } else if (item_id == 0x9F) {
            uint32_t desc = vcall0(cpu, item, 0x3C);
            copy_tdesc16_to_ascii(cpu, desc, eng + 0x1A78u, 0x7F);
            uint32_t desc2 = vcall0(cpu, item, 0x3C);
            if (gcall2(cpu, FN_VALIDATE_DOB_FORMAT, eng, desc2) != 0) {
                menu_push_by_id(cpu, eng, 0x424);
            } else {
                uint32_t desc3 = vcall0(cpu, item, 0x3C);
                if (gcall2(cpu, FN_VALIDATE_DOB_AGE, eng, desc3) != 0) {
                    menu_push_by_id(cpu, eng, 0x425);
                }
            }
        } else if (item_id == 0xA2) {
            uint32_t desc = vcall0(cpu, item, 0x3C);
            copy_tdesc16_to_ascii(cpu, desc, eng + 0x1B78u, 0x7F);
            uint32_t desc2 = vcall0(cpu, item, 0x3C);
            if (gcall2(cpu, FN_VALIDATE_EMAIL, eng, desc2) != 0) {
                menu_push_by_id(cpu, eng, 0x426);
            }
        } else if (item_id == 0x2F) {
            online_save_creds(cpu, eng);
            menu_push_by_id(cpu, eng, 0x41D);
        }
        break;

    case 0x41D: /* Arena Registration Step 3 */
        if (item_id == 1 || item_id == 0x30) {
            menu_pop(cpu, eng);
        } else if (item_id == 0xA0) {
            uint32_t desc = vcall0(cpu, item, 0x3C);
            copy_tdesc16_to_ascii(cpu, desc, eng + 0x1BF8u, 0x7F);
        } else if (item_id == 0xA1) {
            uint32_t desc = vcall0(cpu, item, 0x3C);
            copy_tdesc16_to_ascii(cpu, desc, eng + 0x1C78u, 0x7F);
        } else if (item_id == 0x2F) {
            online_save_creds(cpu, eng);
            menu_push_by_id(cpu, eng, 0x420);
        }
        break;

    case 0x420: /* Arena Registration Step 4 */
        if (item_id == 1 || item_id == 0x30) {
            menu_pop(cpu, eng);
        } else if (item_id == 0xA4) {
            uint32_t desc = vcall0(cpu, item, 0x3C);
            copy_tdesc16_to_ascii(cpu, desc, eng + 0x19B8u, 0x3F);
            uint32_t desc2 = vcall0(cpu, item, 0x3C);
            if (gcall3(cpu, FN_VALIDATE_ARENA_CRED, eng, desc2, 0) != 0) {
                menu_push_by_id(cpu, eng, 0x422);
            }
        } else if (item_id == 0xA5) {
            uint32_t desc = vcall0(cpu, item, 0x3C);
            copy_tdesc16_to_ascii(cpu, desc, eng + 0x19F8u, 0x3F);
            uint32_t desc2 = vcall0(cpu, item, 0x3C);
            if (gcall3(cpu, FN_VALIDATE_ARENA_CRED, eng, desc2, 1) != 0) {
                menu_push_by_id(cpu, eng, 0x423);
            }
        } else if (item_id == 0xA6) {
            uint32_t desc = vcall0(cpu, item, 0x3C);
            copy_tdesc16_to_ascii(cpu, desc, eng + 0x1A38u, 0x3F);
            uint32_t sp_save = cpu->r[13];
            cpu->r[13] -= 0x220u;
            uint32_t buf1 = cpu->r[13] + 0x110u; /* TBuf16<128> */
            uint32_t buf2 = cpu->r[13] + 0x000u; /* TBuf16<128> */
            gcall2(cpu, IMP_TBUFBASE16_CTOR, buf1, 0x80);
            gcall2(cpu, IMP_TBUFBASE16_CTOR, buf2, 0x80);
            append_ascii_to_tdes16(cpu, buf1, eng + 0x19F8u, 0x40);
            append_ascii_to_tdes16(cpu, buf2, eng + 0x1A38u, 0x40);
            uint32_t mismatch = gcall3(cpu, FN_VALIDATE_PASSWORDS_MATCH, eng, buf1, buf2);
            cpu->r[13] = sp_save;
            if (mismatch != 0) {
                menu_push_by_id(cpu, eng, 0x421);
            } else {
                uint32_t desc2 = vcall0(cpu, item, 0x3C);
                if (gcall3(cpu, FN_VALIDATE_ARENA_CRED, eng, desc2, 1) != 0) {
                    menu_push_by_id(cpu, eng, 0x423);
                }
            }
        } else if (item_id == 0xA3) {
            online_save_creds(cpu, eng);
            mem_w32(eng + 0x1CF8u, 1);
            menu_push_by_id(cpu, eng, 0x427);
        }
        break;

    case 0x41E:
    case 0x41F:
        if (item_id == 1 || item_id == 0x31) menu_clear_and_push(cpu, eng, 0x3E8);
        break;

    case 0x448: /* Arena Rankings Submit/Refresh Confirm */
        if (item_id == 0x0A) {
            mem_w32(eng + 0x1CF8u, 3);
            gcall1(cpu, FN_ENGINE_RESET_HIGHSCORES, eng);
            menu_clear_and_push(cpu, eng, 0x42B);
        } else if (item_id == 0x0B) {
            mem_w32(eng + 0x1CF8u, 2);
            gcall1(cpu, FN_ENGINE_RESET_HIGHSCORES, eng);
            menu_clear_and_push(cpu, eng, 0x42B);
        } else {
            menu_pop(cpu, eng);
        }
        break;

    case 0x446: /* Arena Rankings Mode */
        if (item_id == 1 || item_id == 7) {
            menu_pop(cpu, eng);
        } else if (item_id == 0xC5) {
            mem_w32(eng + 0x17F54u, 0);
            menu_push_by_id(cpu, eng, 0x447);
        } else if (item_id == 0xC6) {
            mem_w32(eng + 0x17F54u, 1);
            menu_push_by_id(cpu, eng, 0x447);
        }
        break;

    case 0x447: /* Arena Rankings Scope */
        if (item_id == 1 || item_id == 7) {
            menu_pop(cpu, eng);
        } else if (item_id == 0xC7) {
            mem_w32(eng + 0x17F58u, 0);
            menu_push_by_id(cpu, eng, 0x414);
        } else if (item_id == 0xC8) {
            mem_w32(eng + 0x17F58u, 1);
            menu_push_by_id(cpu, eng, 0x414);
        }
        break;

    case 0x413: /* Arena Online Leaderboard */
        if (item_id == 1 || item_id == 7) {
            menu_clear_and_push(cpu, eng, 0x411);
        } else if (item_id == 0xC5) {
            mem_w32(eng + 0x17F54u, 0);
            mem_w32(eng + 0x17F58u, 1);
            menu_push_by_id(cpu, eng, 0x414);
        } else if (item_id == 0xC6) {
            mem_w32(eng + 0x17F54u, 1);
            mem_w32(eng + 0x17F58u, 1);
            menu_push_by_id(cpu, eng, 0x414);
        } else if (item_id == 0xC9) {
            menu_push_by_id(cpu, eng, 0x448);
        }
        break;

    case 0x415:
        if (item_id == 1 || item_id == 7) menu_pop(cpu, eng);
        else if (item_id == 0x2F) menu_push_by_id(cpu, eng, 0x416);
        break;

    case 0x416:
        if (item_id == 1 || item_id == 7) menu_pop(cpu, eng);
        else if (item_id == 0x2F) menu_push_by_id(cpu, eng, 0x417);
        break;

    case 0x417:
        if (item_id == 7 || item_id == 0x30) menu_pop(cpu, eng);
        else if (item_id == 1 || item_id == 0x31) {
            gcall2(cpu, FN_MENU_POP_TO_PAGE, mem_r32(eng + ENG_OFF_MENU_MGR), 0x415);
        }
        break;

    case 0x427: /* Online Connect Confirm */
        if (item_id == 1 || item_id == 0x0B) menu_clear_and_push(cpu, eng, 0x3E8);
        else if (item_id == 0x0A) menu_clear_and_push(cpu, eng, 0x42B);
        break;

    case 0x428: case 0x429: case 0x42A: case 0x42B: case 0x42C:
    case 0x42D: case 0x42E: case 0x42F: case 0x430: case 0x431:
    case 0x432: case 0x433: case 0x434: case 0x435: case 0x436:
    case 0x437: case 0x43A: case 0x449: case 0x44A: case 0x44B:
    case 0x44C:
        vcall0(cpu, mem_r32(eng + ENG_OFF_ARENA_ONLINE), 0x2C);
        menu_clear_and_push(cpu, eng, 0x44D);
        break;

    case 0x43D: case 0x44D: case 0x44E: case 0x44F: case 0x450:
        vcall0(cpu, mem_r32(eng + ENG_OFF_ARENA_ONLINE), 0x2C);
        menu_clear_and_push(cpu, eng, 0x3E8);
        break;

    case 0x407: /* Single Player Menu */
        if (item_id == 1 || item_id == 7) {
            menu_pop(cpu, eng);
        } else if (item_id == 0x0E) {
            mem_w8(eng + 0x32Cu, mem_r8(eng + 0x17A4u));
            if ((gcall1(cpu, FN_ENGINE_LOAD_GAME_STATE, eng) & 0xFFu) != 0) {
                gcall2(cpu, FN_MENU_CLEAR_STACK, mem_r32(eng + ENG_OFF_MENU_MGR), 0);
                gcall2(cpu, FN_ENGINE_SET_STATE, eng, 0x0C);
            } else {
                gcall1(cpu, FN_ENGINE_DELETE_SAVED_GAME, eng);
                menu_clear_and_push(cpu, eng, 0x461);
            }
        } else if (item_id == 2) {
            mem_w8(eng + 0x32Cu, mem_r8(eng + 0x17A4u));
            mem_w8(eng + 0x338u, 1);
            gcall1(cpu, FN_ENGINE_RESET_SNAKES_VIEW, eng);
            mem_w8(eng + 0x183Cu, 1);
            mem_w8(eng + 0x17ADu, 0);
            mem_w8(eng + ENG_OFF_GAME_MODE, 0);
            if (mem_r32(eng + 0x290u) == 0) {
                mem_w32(eng + 0x1D94u, 0);
                gcall2(cpu, FN_ENGINE_SET_STATE, eng, 4);
            } else {
                menu_push_by_id(cpu, eng, 0x410);
            }
        }
        break;

    case 0x408: /* Multiplayer Menu */
        if (item_id == 1 || item_id == 7) {
            menu_pop(cpu, eng);
        } else if (item_id == 0x15) {
            mem_w8(eng + 0x338u, 0);
            menu_push_by_id(cpu, eng, 0x40B);
            gcall2(cpu, FN_ENGINE_MP_JOIN_GAME, eng, 1);
        } else if (item_id == 2) {
            mem_w8(eng + 0x338u, 1);
            mem_w8(eng + ENG_OFF_GAME_MODE, 2);
            gcall1(cpu, FN_ENGINE_MP_OPEN_HOST_LOBBY, eng);
        }
        break;

    case 0x453: /* Quit Multiplayer Confirm */
        if (item_id == 0x0A) {
            if (mem_r8(eng + 0x338u) != 0) {
                gcall1(cpu, FN_ENGINE_BT_RESTORE_SAVED, eng);
            }
            uint32_t mgr = mem_r32(eng + ENG_OFF_MENU_MGR);
            if ((gcall2(cpu, FN_MENU_IS_PAGE_ON_STACK, mgr, 0x40E) & 0xFFu) != 0) {
                gcall1(cpu, FN_ENGINE_MP_REQUEST_ENDGAME, eng);
            } else {
                gcall1(cpu, FN_ENGINE_MP_DISCONNECT_ALL, eng);
                mgr = mem_r32(eng + ENG_OFF_MENU_MGR);
                if ((gcall2(cpu, FN_MENU_IS_PAGE_ON_STACK, mgr, 0x408) & 0xFFu) != 0) {
                    gcall2(cpu, FN_MENU_UNWIND_TO_PAGE, mgr, 0x408);
                } else {
                    menu_clear_and_push(cpu, eng, 0x3E8);
                }
            }
        } else if (item_id == 1 || item_id == 0x0B) {
            menu_pop(cpu, eng);
        }
        break;

    case 0x451: /* MP Rematch Confirm */
        if (item_id == 0x0A) {
            gcall2(cpu, FN_ENGINE_BUILD_MENU_BG, eng, 0);
            gcall1(cpu, FN_ENGINE_MP_REENTER_LOBBY, eng);
        } else if (item_id == 1 || item_id == 0x0B) {
            gcall2(cpu, FN_ENGINE_BUILD_MENU_BG, eng, 0);
            gcall1(cpu, FN_ENGINE_MP_DISCONNECT_ALL, eng);
            menu_push_by_id(cpu, eng, 0x3E8);
        }
        break;

    case 0x40E: /* MP Game Setup */
        if (item_id == 1 || item_id == 0x25) {
            menu_push_by_id(cpu, eng, 0x453);
        } else if (item_id == 2) {
            gcall1(cpu, FN_ENGINE_MP_START_GAME, eng);
        } else if (item_id == 0x51) {
            uint32_t act = vcall0(cpu, item, 0x5C);
            int32_t first_mp = (int32_t)mem_r32(eng + 0x1D88u);
            int32_t last_mp  = (int32_t)mem_r32(eng + 0x1D8Cu);
            int32_t total    = (int32_t)mem_r32(eng + 0x1D90u);
            if (first_mp >= 0 && last_mp >= first_mp && last_mp < total) {
                if (act == 3) {
                    int32_t idx = (int32_t)mem_r32(eng + 0x1D84u) - 1;
                    if (idx < first_mp || idx > last_mp) idx = last_mp;
                    mem_w32(eng + 0x1D84u, (uint32_t)idx);
                    copy_wstr_guest(eng + 0x17BCu, eng + ENG_OFF_LEVEL_NAMES + ((uint32_t)idx << 8));
                    gcall1(cpu, FN_ENGINE_MP_WELCOME_ALL, eng);
                    menu_refresh(cpu, eng);
                } else if (act == 4) {
                    int32_t idx = (int32_t)mem_r32(eng + 0x1D84u) + 1;
                    if (idx > last_mp || idx < first_mp) idx = first_mp;
                    mem_w32(eng + 0x1D84u, (uint32_t)idx);
                    copy_wstr_guest(eng + 0x17BCu, eng + ENG_OFF_LEVEL_NAMES + ((uint32_t)idx << 8));
                    gcall1(cpu, FN_ENGINE_MP_WELCOME_ALL, eng);
                    menu_refresh(cpu, eng);
                }
            }
        } else if (item_id == 0xB0) {
            uint32_t act = vcall0(cpu, item, 0x5C);
            if (act == 3) {
                uint16_t t = (uint16_t)(mem_r16(eng + 0x17B2u) - 15u);
                mem_w16(eng + 0x17B2u, t);
                if (t <= 0x3Bu) mem_w16(eng + 0x17B2u, 0x258u);
            } else if (act == 4) {
                uint16_t t = (uint16_t)(mem_r16(eng + 0x17B2u) + 15u);
                mem_w16(eng + 0x17B2u, t);
                if (t > 0x258u) mem_w16(eng + 0x17B2u, 0x3Cu);
            }
            gcall1(cpu, FN_ENGINE_MP_WELCOME_ALL, eng);
            menu_refresh(cpu, eng);
        }
        break;

    case 0x410: /* SP Level Select */
        if (item_id == 1 || item_id == 7) {
            menu_pop(cpu, eng);
        } else if (item_id == 0x54) {
            uint32_t act = vcall0(cpu, item, 0x5C);
            if (act == 3 || act == 4) {
                int32_t delta = (act == 3) ? -1 : 1;
                uint32_t flags;
                do {
                    int32_t cur = (int32_t)mem_r32(eng + 0x1D94u) + delta;
                    mem_w32(eng + 0x1D94u, (uint32_t)cur);
                    if (cur < 0) {
                        cur = (int32_t)mem_r32(eng + 0x290u);
                        mem_w32(eng + 0x1D94u, (uint32_t)cur);
                    }
                    if ((int32_t)mem_r32(eng + 0x1D94u) > (int32_t)mem_r32(eng + 0x290u)) {
                        mem_w32(eng + 0x1D94u, 0);
                    }
                    cur = (int32_t)mem_r32(eng + 0x1D94u);
                    flags = mem_r32(eng + ENG_OFF_LEVEL_FLAGS + (uint32_t)cur * 4u);
                } while ((flags & 0x3000u) != 0);
                menu_refresh(cpu, eng);
            } else if (act == 1) {
                int32_t cur = (int32_t)mem_r32(eng + 0x1D94u) - 1;
                mem_w32(eng + 0x1D94u, (uint32_t)cur);
                while (cur >= 0) {
                    if ((mem_r32(eng + ENG_OFF_LEVEL_FLAGS + (uint32_t)cur * 4u) & 0x1000u) == 0) break;
                    cur--;
                    mem_w32(eng + 0x1D94u, (uint32_t)cur);
                }
                cur = (int32_t)mem_r32(eng + 0x1D94u) + 1;
                mem_w32(eng + 0x1D94u, (uint32_t)cur);
                copy_wstr_guest(eng + 0x17BCu, eng + ENG_OFF_LEVEL_NAMES + ((uint32_t)cur << 8));
                mem_w8(eng + 0x19A8u, 1);
                gcall2(cpu, FN_ENGINE_SET_STATE, eng, 4);
            }
        }
        break;

    case 0x3EB:
    case 0x40A: /* Options */
        switch (item_id) {
        case 1:
        case 7:
            menu_pop(cpu, eng);
            gcall1(cpu, FN_ENGINE_SAVE_SETTINGS_L, eng);
            break;
        case 0x10: menu_push_by_id(cpu, eng, 0x3EE); break;
        case 0x11: menu_push_by_id(cpu, eng, 0x3F0); break;
        case 0x12: menu_push_by_id(cpu, eng, 0x3EF); break;
        case 0xAD: menu_push_by_id(cpu, eng, 0x442); break;
        default: break;
        }
        break;

    case 0x442: /* Bluetooth Options */
        if (item_id == 1 || item_id == 7) {
            uint8_t cur_pwr = (uint8_t)(gcall1(cpu, FN_ENGINE_BT_IS_POWER_ON, eng) & 0xFFu);
            if (mem_r8(eng + 0x344u) != cur_pwr) {
                gcall2(cpu, FN_ENGINE_SET_STATE, eng, 0x16);
            }
            menu_pop(cpu, eng);
        } else if (item_id == 0xAE) {
            uint32_t desc = vcall0(cpu, item, 0x3C);
            gcall2(cpu, IMP_TDES16_COPY, eng + 0x9C4u, desc);
            gcall2(cpu, FN_ENGINE_BT_SET_NAME, eng, eng + 0x9C4u);
            mem_w8(eng + 0x9C1u, 1);
            menu_refresh(cpu, eng);
        } else if (item_id == 0xAF) {
            uint32_t act = vcall0(cpu, item, 0x5C);
            if (act == 3 || act == 4) {
                mem_w8(eng + 0x344u, mem_r8(eng + 0x344u) ^ 1u);
            }
            menu_refresh(cpu, eng);
        }
        break;

    case 0x443: /* Bluetooth Power-On Prompt */
        if (item_id == 0x0A) gcall2(cpu, FN_ENGINE_BT_SET_POWER, eng, 1);
        else if (item_id == 1 || item_id == 0x0B) menu_clear_and_push(cpu, eng, 0x3E8);
        break;

    case 0x45F: /* Comms Error */
        if (item_id == 1 || item_id == 0x31) menu_clear_and_push(cpu, eng, 0x3E8);
        break;

    case 0x3EA: /* Extras / Options Root */
        if (item_id == 1 || item_id == 7) menu_pop(cpu, eng);
        else if (item_id == 4) menu_push_by_id(cpu, eng, 0x3EB);
        else if (item_id == 0xCB) menu_push_by_id(cpu, eng, 0x454);
        else if (item_id == 0xC3) gcall2(cpu, FN_ENGINE_SET_STATE, eng, 0x12);
        break;

    case 0x454: /* Reset Submenu */
        if (item_id == 1 || item_id == 7) menu_pop(cpu, eng);
        else if (item_id == 0x87) menu_push_by_id(cpu, eng, 0x409);
        else if (item_id == 0xCC) menu_push_by_id(cpu, eng, 0x455);
        break;

    case 0x3F9: /* Quit Single Player Confirm */
        if (item_id == 0x0A) {
            if (mem_r32(eng + ENG_OFF_PREV_STATE) == 0x11u && mem_r8(eng + 0x338u) != 0) {
                gcall1(cpu, FN_ENGINE_MP_DISCONNECT_ALL, eng);
            }
            gcall2(cpu, FN_ENGINE_BUILD_MENU_BG, eng, 0);
            menu_clear_and_push(cpu, eng, 0x3E8);
        } else if (item_id == 1 || item_id == 0x0B) {
            menu_pop(cpu, eng);
        }
        break;

    case 0x3FA: /* Quit MP Game Confirm */
        if (item_id == 0x0A) gcall1(cpu, FN_ENGINE_RETURN_TO_MAIN_MENU, eng);
        else if (item_id == 1 || item_id == 0x0B) menu_pop(cpu, eng);
        break;

    case 0x409: /* Reset High Scores Confirm */
        if (item_id == 0x0A) {
            for (int i = 0; i < 10; i++) {
                uint32_t off = (uint32_t)i * 0x2CCu; /* 179 * 4 = 716 bytes */
                gcall1(cpu, FN_SCORE_RECORD_RESET, eng + 0x839Cu + off);
                gcall1(cpu, FN_SCORE_RECORD_RESET, eng + 0x9F94u + off);
                gcall1(cpu, FN_SCORE_RECORD_RESET, eng + 0xBB8Cu + off);
            }
            gcall1(cpu, FN_ENGINE_SAVE_SETTINGS_L, eng);
        }
        menu_pop(cpu, eng);
        break;

    case 0x455: /* Reset All Data Confirm */
        if (item_id == 0x0A) {
            gcall1(cpu, FN_ENGINE_RESET_ALL_DATA, eng);
            gcall2(cpu, FN_ENGINE_SET_STATE, eng, 0x17);
        } else if (item_id == 1 || item_id == 0x0B) {
            menu_pop(cpu, eng);
        }
        break;

    case 0x3FB: case 0x3FC: case 0x3FD: case 0x3FE: case 0x3FF:
    case 0x400: case 0x401: case 0x402: case 0x403:
        if (item_id == 0x2F) menu_push_by_id(cpu, eng, page_id + 1u);
        else if (item_id == 1 || item_id == 0x30) menu_pop(cpu, eng);
        break;

    case 0x404:
        if (item_id == 0x2F) gcall2(cpu, FN_MENU_POP_TO_PAGE, mem_r32(eng + ENG_OFF_MENU_MGR), 0x3FB);
        else if (item_id == 1 || item_id == 0x30) menu_pop(cpu, eng);
        break;

    case 0x419: case 0x421: case 0x422: case 0x423:
    case 0x424: case 0x425: case 0x426:
        if (item_id == 1 || item_id == 7) menu_pop(cpu, eng);
        break;

    case 0x414: /* Rankings View */
        if (item_id == 1 || item_id == 7) {
            menu_pop(cpu, eng);
        } else if (item_id == 0x71) {
            mem_w32(eng + 0x17F58u, (mem_r32(eng + 0x17F58u) == 0) ? 1u : 0u);
            menu_refresh(cpu, eng);
        }
        break;

    case 0x40B: /* Bluetooth Device Discovery */
        if (item_id == 1 || item_id == 0x25) {
            if (mem_r8(eng + 0x32Eu) != 0) menu_clear_and_push(cpu, eng, 0x3E8);
            else menu_pop(cpu, eng);
            gcall1(cpu, FN_ENGINE_MP_STOP_DISCOVERY, eng);
            gcall1(cpu, FN_ENGINE_BT_FREE_SEARCHER, eng);
        } else if (item_id == 0x41) {
            gcall2(cpu, FN_ENGINE_MP_START_DISCOVERY, eng, (mem_r8(eng + 0x32Eu) == 0) ? 1u : 0u);
        } else if (item_id == 0x40) {
            uint32_t sel = gcall1(cpu, FN_LISTBOX_GET_SELECTED, item);
            if (sel != 0) {
                gcall1(cpu, FN_ENGINE_MP_STOP_DISCOVERY, eng);
                mem_w32(eng + 0x314u, 0);
                if (mem_r8(eng + 0x32Eu) != 0) {
                    mem_w32(eng + 0x1818Cu, sel);
                    menu_clear_and_push(cpu, eng, 0x43E);
                } else {
                    uint32_t dev_src = mem_r32(sel);
                    uint32_t sp_save = cpu->r[13];
                    cpu->r[13] -= 0x240u;
                    uint32_t dev_copy = cpu->r[13];
                    memcpy(mem_ptr(dev_copy), mem_ptr(dev_src), 0x230u);
                    gcall2(cpu, FN_ENGINE_MP_CONNECT_DEVICE, eng, dev_copy);
                    cpu->r[13] = sp_save;
                }
            }
        }
        break;

    case 0x3EE: /* Controls Rebinding */
        if (item_id == 0x0C) {
            menu_pop(cpu, eng);
        } else if (item_id == 0x1C) {
            gcall1(cpu, FN_ENGINE_INIT_DEFAULT_KEYS, eng);
            menu_refresh(cpu, eng);
        } else if (item_id == 1) {
            uint32_t ok_w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x0C);
            bool ok_enabled = (mem_r8(ok_w + 0x18u) != 0 && mem_r8(ok_w + 0x19u) != 0);
            if (!ok_enabled) gcall1(cpu, FN_ENGINE_INIT_DEFAULT_KEYS, eng);
            menu_pop(cpu, eng);
        } else if (item_id >= 0x33u && item_id <= 0x3Bu) {
            if (mem_r32(item + 0x150u) != 1u) {
                uint32_t action = mem_r32(item + 0x158u);
                if (action != 0) {
                    gcall3(cpu, FN_ENGINE_REBIND_KEY, eng, action, mem_r32(item + 0x154u));
                }
                menu_refresh(cpu, eng);
            }
        }
        break;

    case 0x3EF: /* Language Select */
        menu_pop(cpu, eng);
        switch (item_id) {
        case 0x1D: mem_w32(eng + 0x19A4u, 1); break;
        case 0x1E: mem_w32(eng + 0x19A4u, 2); break;
        case 0x1F: mem_w32(eng + 0x19A4u, 5); break;
        case 0x20: mem_w32(eng + 0x19A4u, 3); break;
        case 0x21: mem_w32(eng + 0x19A4u, 4); break;
        case MENU_ITEM_LANG_RU: mem_w32(eng + 0x19A4u, I18N_LANG_RU); break;
        default: break;
        }
        if (item_id != 7 && item_id != 1) {
            if (mem_r32(eng + 0x19A4u) != mem_r32(eng + ENG_OFF_LANG_ID)) {
                gcall2(cpu, FN_ENGINE_SET_STATE, eng, 0x15);
            }
        }
        break;

    case 0x3F0: /* Audio Settings */
        if (item_id == 1 || item_id == 7 || item_id == 0x0C) {
            menu_pop(cpu, eng);
        } else if (item_id == 0x22) {
            int32_t val = fx12_trunc_to_int((int32_t)gcall1(cpu, FN_SLIDER_GET_VALUE, item));
            if ((int32_t)mem_r32(eng + ENG_OFF_SFX_VOL) != val) {
                mem_w32(eng + ENG_OFF_SFX_VOL, (uint32_t)val);
                mem_w8(eng + ENG_OFF_SFX_ON, (val > 1) ? 1 : 0);
                gcall1(cpu, FN_ENGINE_APPLY_AUDIO, eng);
                vcall2(cpu, eng + 4u, 0x20, 0, 1);
            }
            menu_refresh(cpu, eng);
        } else if (item_id == 0x23) {
            int32_t val = fx12_trunc_to_int((int32_t)gcall1(cpu, FN_SLIDER_GET_VALUE, item));
            if ((int32_t)mem_r32(eng + ENG_OFF_MUSIC_VOL) != val) {
                mem_w32(eng + ENG_OFF_MUSIC_VOL, (uint32_t)val);
                mem_w8(eng + ENG_OFF_MUSIC_ON, (val > 1) ? 1 : 0);
                gcall1(cpu, FN_ENGINE_APPLY_AUDIO, eng);
                if (mem_r8(eng + ENG_OFF_MUSIC_ON) == 0) {
                    gcall1(cpu, FN_MIXER_STOP_GROOVE, mem_r32(eng + ENG_OFF_MIXER));
                } else {
                    gcall2(cpu, FN_MIXER_PLAY_GROOVE, mem_r32(eng + ENG_OFF_MIXER), mem_r32(eng + ENG_OFF_MENU_GROOVE));
                }
            }
            menu_refresh(cpu, eng);
        } else if (item_id == 0x24) {
            int32_t val = fx12_trunc_to_int((int32_t)gcall1(cpu, FN_SLIDER_GET_VALUE, item));
            if ((int32_t)mem_r32(eng + ENG_OFF_MASTER_VOL) != val) {
                mem_w32(eng + ENG_OFF_MASTER_VOL, (uint32_t)val);
                if ((int32_t)mem_r32(eng + ENG_OFF_MUSIC_VOL) <= 1) {
                    mem_w8(eng + ENG_OFF_SFX_ON, 0);
                    mem_w8(eng + ENG_OFF_MUSIC_ON, 0);
                } else {
                    mem_w8(eng + ENG_OFF_SFX_ON, ((int32_t)mem_r32(eng + ENG_OFF_SFX_VOL) > 1) ? 1 : 0);
                    mem_w8(eng + ENG_OFF_MUSIC_ON, ((int32_t)mem_r32(eng + ENG_OFF_MUSIC_VOL) > 1) ? 1 : 0);
                }
                gcall2(cpu, FN_MIXER_SET_MASTER_VOL, mem_r32(eng + ENG_OFF_MIXER), mem_r32(eng + ENG_OFF_MASTER_VOL));
                gcall1(cpu, FN_ENGINE_APPLY_AUDIO, eng);
                if (mem_r8(eng + ENG_OFF_MUSIC_ON) == 0) {
                    gcall1(cpu, FN_MIXER_STOP_GROOVE, mem_r32(eng + ENG_OFF_MIXER));
                } else {
                    gcall2(cpu, FN_MIXER_PLAY_GROOVE, mem_r32(eng + ENG_OFF_MIXER), mem_r32(eng + ENG_OFF_MENU_GROOVE));
                }
                vcall2(cpu, eng + 4u, 0x20, 0, 1);
            }
        }
        break;

    case 0x3F1:
    case 0x45C: /* Pause Menu */
        if (item_id == 0x0D) {
            menu_push_by_id(cpu, eng, is_active_mp_session(eng) ? 0x3FAu : 0x3F9u);
        } else if (item_id == 3) {
            menu_push_by_id(cpu, eng, 0x40A);
        } else if (item_id == 0x2E) {
            menu_push_by_id(cpu, eng, 0x3FB);
        } else if (item_id == 1 || item_id == 0x0E) {
            if (item_id == 1 && mem_r32(eng + 0x17A4u) != (uint32_t)mem_r8(eng + 0x32Cu)) {
                break;
            }
            gcall1(cpu, FN_DEBUG_LOG, STR_DBG_CONTINUE_PAUSED);
            if (is_active_mp_session(eng)) gcall1(cpu, FN_ENGINE_MP_CONTINUE_GAME, eng);
            else gcall1(cpu, FN_ENGINE_RESUME_FROM_MENU, eng);
        }
        break;

    case 0x40D: /* Host Lobby */
        if (item_id == 1 || item_id == 0x25) {
            menu_push_by_id(cpu, eng, 0x453);
        } else if (item_id == 2) {
            gcall1(cpu, FN_ENGINE_MP_DECLARE_PLAYERS, eng);
        } else if (item_id >= 0xB2u && item_id <= 0xB4u) {
            uint32_t slot = item_id - 0xB1u; /* 1, 2, 3 */
            uint32_t act = vcall0(cpu, item, 0x5C);
            if (act == 3 || act == 4) {
                uint32_t cur = mem_r32(eng + 0x1840u + slot * 4u);
                mem_w32(eng + 0x1840u + slot * 4u, (cur == 0) ? 1u : 0u);
            }
            menu_refresh(cpu, eng);
        } else if (item_id >= 0xB7u && item_id <= 0xB9u) {
            mem_w32(eng + 0x1708u, item_id - 0xB6u);
            menu_push_by_id(cpu, eng, 0x458);
        } else if (item_id >= 0xBBu && item_id <= 0xBDu) {
            mem_w32(eng + 0x1704u, item_id - 0xBAu);
            menu_push_by_id(cpu, eng, 0x457);
        }
        break;

    case 0x458: /* Kick Player Confirm */
        menu_pop(cpu, eng);
        if (item_id == 0x0A) {
            gcall2(cpu, FN_ENGINE_MP_KICK_PLAYER, eng, mem_r32(eng + 0x1708u));
        }
        break;

    case 0x457: /* Accept/Reject Join Request */
        if (item_id == 0x0A) {
            menu_pop(cpu, eng);
            gcall3(cpu, FN_ENGINE_MP_ACCEPT_PLAYER, eng, mem_r32(eng + 0x1704u), 6);
        } else if (item_id == 1 || item_id == 0x0B) {
            menu_pop(cpu, eng);
            gcall3(cpu, FN_ENGINE_MP_ACCEPT_PLAYER, eng, mem_r32(eng + 0x1704u), 7);
        }
        break;

    case 0x452: case 0x459: case 0x45B: case 0x45D: case 0x45E:
        if (item_id == 1 || item_id == 0x25 || item_id == 0x31) {
            gcall1(cpu, FN_ENGINE_MP_DISCONNECT_ALL, eng);
            gcall2(cpu, FN_ENGINE_BUILD_MENU_BG, eng, 0);
            uint32_t mgr = mem_r32(eng + ENG_OFF_MENU_MGR);
            if ((gcall2(cpu, FN_MENU_IS_PAGE_ON_STACK, mgr, 0x408) & 0xFFu) != 0) {
                gcall2(cpu, FN_MENU_UNWIND_TO_PAGE, mgr, 0x408);
            } else {
                menu_clear_and_push(cpu, eng, 0x3E8);
            }
        }
        break;

    case 0x3F2: case 0x3F6: case 0x3F7: case 0x40C: case 0x45A:
        if (item_id == 1 || item_id == 0x25 || item_id == 0x31) {
            menu_push_by_id(cpu, eng, 0x453);
        }
        break;

    case 0x3F8:
        if (item_id == 0x0D) menu_clear_and_push(cpu, eng, 0x3E8);
        break;

    case 0x43F: case 0x440: case 0x441:
        if (item_id == 1 || item_id == 7 || item_id == 0x25) {
            gcall1(cpu, FN_ENGINE_BT_FREE_SEARCHER, eng);
            menu_clear_and_push(cpu, eng, 0x3E8);
        }
        break;

    case 0x43B:
    case 0x43C:
        menu_clear_and_push(cpu, eng, 0x3E8);
        break;

    case 0x43E:
        break;

    default:
        if (item_id == 1 || item_id == 0x0D) menu_clear_and_push(cpu, eng, 0x3E8);
        break;
    }

    cpu->r[0] = 1;
    return true;
}

bool decomp_engine_on_button_pressed_thunk(Cpu *cpu) {
    cpu->r[0] -= 4u;
    return decomp_engine_on_button_pressed(cpu);
}

/* ========================================================================= */
/*  0x10027A00: CgameEngine::OnPageEnter(CMenuPage *)                        */
/*  0x10094F44: MI thunk (r0 -= 4 -> 0x10027A00)                             */
/* ========================================================================= */
static void set_reg_field_placeholder(Cpu *cpu, uint32_t page, uint32_t item_id, uint32_t loc_id) {
    uint32_t w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, item_id);
    uint32_t loc = gcall0(cpu, FN_LOC_INSTANCE);
    uint32_t str = gcall2(cpu, FN_LOC_GET_STR, loc, loc_id);
    vcall1(cpu, w, 0x40, str);
}

bool decomp_engine_on_page_enter(Cpu *cpu) {
    uint32_t eng  = cpu->r[0];
    uint32_t page = cpu->r[1];

    mem_w32(eng + ENG_OFF_STATE, 1);
    uint32_t mixer = mem_r32(eng + ENG_OFF_MIXER);
    if (mixer != 0 && mem_r8(eng + ENG_OFF_MUSIC_ON) != 0) {
        gcall2(cpu, FN_MIXER_PLAY_GROOVE, mixer, mem_r32(eng + ENG_OFF_MENU_GROOVE));
    }

    uint32_t page_id = mem_r32(page + 0x1Cu);
    switch (page_id) {
    case 0x42D: {
        uint32_t w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0xCA);
        gcall2(cpu, FN_PROGRESS_SET_VALUE, w, 0);
        break;
    }

    case 0x440: {
        uint32_t w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0xAA);
        gcall2(cpu, FN_PROGRESS_SET_VALUE, w, 0x400000u);
        mem_w32(w + 0x258u, 1);
        break;
    }

    case 0x3E8:
        vcall0(cpu, eng + 4u, 0x1C); /* ResetBacklight */
        gcall2(cpu, FN_ENGINE_BUILD_MENU_BG, eng, 1);
        break;

    case 0x419: { /* High Scores Screen */
        static const uint32_t kHsItems[5][3] = {
            { 0x72, 0x7C, 0x77 },
            { 0x73, 0x7D, 0x78 },
            { 0x74, 0x7E, 0x79 },
            { 0x75, 0x7F, 0x7A },
            { 0x76, 0x80, 0x7B },
        };
        uint32_t mgr = mem_r32(eng + ENG_OFF_MENU_MGR);
        uint32_t loc = mem_r32(mgr + 0x28Cu);

        uint32_t sp_save = cpu->r[13];
        cpu->r[13] -= 0x120u;
        uint32_t tptr_va  = cpu->r[13] + 0x00u; /* TPtrC16 (8 bytes) */
        uint32_t pad_va   = cpu->r[13] + 0x10u; /* 0x40 bytes UTF-16 */
        uint32_t num_va   = cpu->r[13] + 0x60u; /* 0x80 bytes UTF-16 */

        for (int i = 0; i < 5; i++) {
            uint32_t rec_off = (uint32_t)i * 0x2CCu;

            /* Column 0: Total Score (zero-padded to 7 digits) */
            uint32_t w0 = gcall2(cpu, FN_PAGE_FIND_ITEM, page, kHsItems[i][0]);
            uint32_t score0 = mem_r32(eng + 0x839Cu + rec_off);
            format_u32_utf16(num_va, score0, 1, 0x40);
            gcall2(cpu, IMP_MEM_FILLZ, pad_va, 0x40);
            int32_t slen = 0;
            while (mem_r16(num_va + (uint32_t)slen * 2u) != 0) slen++;
            int32_t pad = 7 - slen;
            for (int32_t j = 0; j < pad + slen; j++) {
                if (j < pad) mem_w16(pad_va + (uint32_t)j * 2u, (uint16_t)'0');
                else mem_w16(pad_va + (uint32_t)j * 2u, mem_r16(num_va + (uint32_t)(j - pad) * 2u));
            }
            gcall2(cpu, FN_TEXT_SET_WSTR, w0, pad_va);

            /* Column 1: Score table 2 formatted with 0x5DED8284 */
            uint32_t w1 = gcall2(cpu, FN_PAGE_FIND_ITEM, page, kHsItems[i][1]);
            uint32_t score1 = mem_r32(eng + 0x9F94u + rec_off);
            if (score1 != 0) {
                format_u32_utf16(num_va, score1, 0, 0x10);
            } else {
                mem_w16(num_va, (uint16_t)'0');
                mem_w16(num_va + 2u, 0);
            }
            gcall2(cpu, IMP_TPTRC16_CTOR_PTR, tptr_va, num_va);
            uint32_t fmt1 = gcall3(cpu, FN_LOC_FORMAT_STR, loc, 0x5DED8284u, tptr_va);
            vcall1(cpu, w1, 0x40, fmt1);

            /* Column 2: Score table 3 formatted with 0x5DED802B */
            uint32_t w2 = gcall2(cpu, FN_PAGE_FIND_ITEM, page, kHsItems[i][2]);
            uint32_t score2 = mem_r32(eng + 0xBB8Cu + rec_off);
            if (score2 != 0) {
                format_u32_utf16(num_va, score2, 0, 0x10);
            } else {
                mem_w16(num_va, (uint16_t)'0');
                mem_w16(num_va + 2u, 0);
            }
            gcall2(cpu, IMP_TPTRC16_CTOR_PTR, tptr_va, num_va);
            uint32_t fmt2 = gcall3(cpu, FN_LOC_FORMAT_STR, loc, 0x5DED802Bu, tptr_va);
            vcall1(cpu, w2, 0x40, fmt2);
        }
        cpu->r[13] = sp_save;
        break;
    }

    case 0x45D:
    case 0x45E: {
        uint32_t w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x44);
        uint32_t slot = mem_r8(eng + 0x32Du);
        uint32_t ptrz = gcall1(cpu, IMP_TDES16_PTRZ, eng + 0xE00u + slot * 0x230u);
        gcall2(cpu, FN_TEXT_SET_WSTR, w, ptrz);
        break;
    }

    case 0x458: {
        uint32_t w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x26);
        uint32_t slot = mem_r32(eng + 0x1708u);
        uint32_t ptrz = gcall1(cpu, IMP_TDES16_PTRZ, eng + 0xE00u + slot * 0x230u);
        gcall2(cpu, FN_TEXT_SET_WSTR, w, ptrz);
        break;
    }

    case 0x457: {
        uint32_t w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x26);
        uint32_t slot = mem_r32(eng + 0x1704u);
        uint32_t ptrz = gcall1(cpu, IMP_TDES16_PTRZ, eng + 0xE00u + slot * 0x230u);
        gcall2(cpu, FN_TEXT_SET_WSTR, w, ptrz);
        break;
    }

    case 0x3F9: case 0x3FA: case 0x409:
    case 0x445: case 0x453: case 0x455:
        gcall2(cpu, FN_MENU_FOCUS_ITEM, mem_r32(eng + ENG_OFF_MENU_MGR), 0x0B);
        break;

    case 0x40B: { /* BT Device Discovery */
        if (mem_r8(eng + 0x32Eu) != 0) {
            vcall0(cpu, gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x44), 0x18);
            vcall0(cpu, gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0xCF), 0x18);
            vcall0(cpu, gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0xD0), 0x14);
        } else {
            vcall0(cpu, gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x44), 0x14);
            vcall0(cpu, gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0xCF), 0x14);
            vcall0(cpu, gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0xD0), 0x18);
            uint32_t loc = mem_r32(mem_r32(eng + ENG_OFF_MENU_MGR) + 0x28Cu);
            uint32_t w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x44);
            uint32_t fmt = gcall3(cpu, FN_LOC_FORMAT_STR, loc, 0x5DED8094u, eng + 0x9C4u);
            vcall1(cpu, w, 0x40, fmt);
        }
        break;
    }

    case 0x413: {
        uint32_t w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0xC9);
        uint32_t online = mem_r32(eng + ENG_OFF_ARENA_ONLINE);
        if ((vcall0(cpu, online, 0x40) & 0xFFu) != 0) vcall0(cpu, w, 0x0C);
        else vcall0(cpu, w, 0x10);
        break;
    }

    case 0x41A: { /* Arena Login */
        uint32_t sp_save = cpu->r[13];
        cpu->r[13] -= 0x130u;
        uint32_t wbuf_va = cpu->r[13] + 0x00u;  /* 0x100 bytes */
        uint32_t tptr_va = cpu->r[13] + 0x100u; /* TPtr16 */
        gcall3(cpu, IMP_TPTR16_CTOR_PTR, tptr_va, wbuf_va, 0x80);
        vcall1(cpu, mem_r32(eng + ENG_OFF_ARENA_ONLINE), 0x38, eng + 0x19B8u);

        /* Username (0x98) */
        gcall2(cpu, IMP_MEM_FILLZ, wbuf_va, 0x100);
        append_ascii_to_tdes16(cpu, tptr_va, eng + 0x19B8u, 0x40);
        uint32_t w_user = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x98);
        uint32_t cur_user = vcall0(cpu, w_user, 0x3C);
        if ((cur_user != 0 && gcall3(cpu, FN_VALIDATE_ARENA_CRED, eng, cur_user, 0) != 0) ||
            gcall3(cpu, FN_VALIDATE_ARENA_CRED, eng, tptr_va, 0) == 0) {
            gcall2(cpu, FN_TEXT_SET_WSTR, w_user, wbuf_va);
        }

        /* Password (0x99) */
        gcall2(cpu, IMP_MEM_FILLZ, wbuf_va, 0x100);
        append_ascii_to_tdes16(cpu, tptr_va, eng + 0x19F8u, 0x40);
        uint32_t w_pass = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x99);
        uint32_t cur_pass = vcall0(cpu, w_pass, 0x3C);
        if ((cur_pass != 0 && gcall3(cpu, FN_VALIDATE_ARENA_CRED, eng, cur_pass, 1) != 0) ||
            gcall3(cpu, FN_VALIDATE_ARENA_CRED, eng, tptr_va, 1) == 0) {
            gcall2(cpu, FN_TEXT_SET_WSTR, w_pass, wbuf_va);
        }

        cpu->r[13] = sp_save;
        uint32_t w_save = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x9B);
        vcall0(cpu, w_save, 0x10);
        break;
    }

    case 0x41F: { /* Clear Arena Registration Fields */
        uint32_t mgr = mem_r32(eng + ENG_OFF_MENU_MGR);
        uint32_t p1 = gcall2(cpu, FN_MENU_FIND_PAGE, mgr, 0x41B);
        set_reg_field_placeholder(cpu, p1, 0x9C, 0x5DED8202u);
        set_reg_field_placeholder(cpu, p1, 0x9D, 0x5DED8202u);
        set_reg_field_placeholder(cpu, p1, 0x9E, 0x5DED8202u);

        uint32_t p2 = gcall2(cpu, FN_MENU_FIND_PAGE, mgr, 0x41C);
        set_reg_field_placeholder(cpu, p2, 0x9F, 0x5DED8203u);
        set_reg_field_placeholder(cpu, p2, 0xA2, 0x5DED8202u);

        uint32_t p3 = gcall2(cpu, FN_MENU_FIND_PAGE, mgr, 0x41D);
        set_reg_field_placeholder(cpu, p3, 0xA0, 0x5DED8202u);
        set_reg_field_placeholder(cpu, p3, 0xA1, 0x5DED8202u);

        uint32_t p4 = gcall2(cpu, FN_MENU_FIND_PAGE, mgr, 0x420);
        set_reg_field_placeholder(cpu, p4, 0xA4, 0x5DED8202u);
        set_reg_field_placeholder(cpu, p4, 0xA5, 0x5DED8202u);
        set_reg_field_placeholder(cpu, p4, 0xA6, 0x5DED8202u);
        break;
    }

    case 0x414:
        mem_w32(eng + 0x8394u, 0);
        menu_refresh(cpu, eng);
        break;

    case 0x40D: /* Host Lobby */
        if (mem_r8(eng + 0x338u) != 0) {
            uint32_t w2 = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 2);
            vcall0(cpu, w2, 0x14);
            vcall0(cpu, w2, 0x0C);
            uint32_t wc1 = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0xC1);
            vcall0(cpu, wc1, 0x18);
            vcall0(cpu, wc1, 0x10);
        }
        menu_refresh(cpu, eng);
        break;

    case 0x40E: { /* MP Game Setup */
        if (mem_r8(eng + 0x338u) != 0) {
            uint32_t w51 = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x51);
            vcall0(cpu, w51, 0x14); vcall0(cpu, w51, 0x0C);
            uint32_t wb0 = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0xB0);
            vcall0(cpu, wb0, 0x14); vcall0(cpu, wb0, 0x0C);
            uint32_t w2 = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 2);
            vcall0(cpu, w2, 0x14); vcall0(cpu, w2, 0x0C);
            uint32_t wc2 = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0xC2);
            vcall0(cpu, wc2, 0x18); vcall0(cpu, wc2, 0x10);
        } else {
            uint32_t w51 = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x51);
            vcall0(cpu, w51, 0x14); vcall0(cpu, w51, 0x10);
            uint32_t wb0 = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0xB0);
            vcall0(cpu, wb0, 0x14); vcall0(cpu, wb0, 0x10);
            uint32_t w2 = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 2);
            vcall0(cpu, w2, 0x18); vcall0(cpu, w2, 0x10);
            uint32_t wc2 = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0xC2);
            vcall0(cpu, wc2, 0x14); vcall0(cpu, wc2, 0x0C);
            uint32_t w25 = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x25);
            gcall2(cpu, FN_MENU_SET_FOCUSED_WIDGET, mem_r32(eng + ENG_OFF_MENU_MGR), w25);
        }
        menu_refresh(cpu, eng);
        break;
    }

    case 0x442:
        mem_w8(eng + 0x344u, (uint8_t)gcall1(cpu, FN_ENGINE_BT_IS_POWER_ON, eng));
        menu_refresh(cpu, eng);
        break;

    case 0x410: {
        uint32_t idx = mem_r32(eng + 0x1D94u);
        while ((mem_r32(eng + ENG_OFF_LEVEL_FLAGS + idx * 4u) & 0x3000u) != 0) {
            idx++;
            mem_w32(eng + 0x1D94u, idx);
        }
        menu_refresh(cpu, eng);
        break;
    }

    case 0x3EE: case 0x3F0: case 0x408: case 0x45C:
    case MENU_PAGE_PORT_VISUALS:
    case MENU_PAGE_PORT_HD_EFFECTS:
    case MENU_PAGE_PORT_CONTROLS:
    case MENU_PAGE_PORT_CTRL_TUNING:
    case MENU_PAGE_PORT_TOUCH:
    case MENU_PAGE_PORT_DECK_STYLE:
    case MENU_PAGE_PORT_MULTIPLAYER:
    case MENU_PAGE_PORT_SEND_GAME:
        menu_refresh(cpu, eng);
        break;

    case 0x407: { /* Single Player Menu */
        uint32_t w = gcall2(cpu, FN_PAGE_FIND_ITEM, page, 0x0E);
        if ((gcall1(cpu, FN_ENGINE_HAS_SAVED_GAME, eng) & 0xFFu) != 0) {
            vcall0(cpu, w, 0x0C);
            gcall2(cpu, FN_MENU_FOCUS_ITEM, mem_r32(eng + ENG_OFF_MENU_MGR), 0x0E);
        } else {
            vcall0(cpu, w, 0x10);
            gcall2(cpu, FN_MENU_FOCUS_ITEM, mem_r32(eng + ENG_OFF_MENU_MGR), 2);
        }
        break;
    }

    default:
        break;
    }

    return true;
}

bool decomp_engine_on_page_enter_thunk(Cpu *cpu) {
    cpu->r[0] -= 4u;
    return decomp_engine_on_page_enter(cpu);
}
