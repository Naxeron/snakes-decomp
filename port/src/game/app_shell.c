/*
 * Clean-room C decompilation of Snakes (6r45_1.app) Symbian S60 Application Shell:
 * CSnakesApplication, CSnakesDocument, CSnakesAppUi, CSnakesContainer,
 * CSnakesEdwin, CSnakesDateEdwin (0x1008A1E8..0x1008B840 + 3 MI thunks, 39 entries).
 */
#include "app_shell.h"
#include "../runtime/mem.h"
#include "../runtime/hle.h"

extern void recomp_call(Cpu *cpu, uint32_t addr);

/* ================= Imported Symbian Stubs ================= */
#define IMP_GAMEUTILS_16                0x1009237Cu
#define IMP_CCOEENV_STATIC              0x1009250Cu
#define IMP_CCOEENV_ALLOC_RES16_LC      0x1009251Cu
#define IMP_CCOECONTROL_WHOLE_SCREEN    0x1009252Cu
#define IMP_CCOECONTROL_WINDOW          0x1009253Cu
#define IMP_CCOEAPPUI_ADD_TO_STACK_L    0x1009254Cu
#define IMP_CCOECONTROL_SET_FOCUS       0x1009255Cu
#define IMP_CCOEAPPUI_REMOVE_FROM_STACK 0x1009256Cu
#define IMP_CCOECONTROL_CTOR            0x1009257Cu
#define IMP_CCOECONTROL_CREATE_WIN_L    0x1009258Cu
#define IMP_CCOECONTROL_SET_RECT        0x1009259Cu
#define IMP_CCOECONTROL_DTOR            0x100925ACu
#define IMP_CCOECONTROL_DRAW_NOW        0x100925BCu
#define IMP_CEIKAPP_CTOR                0x1009285Cu
#define IMP_CEIKONENV_ALERT_WIN         0x1009286Cu
#define IMP_CEIKDOC_CTOR                0x1009287Cu
#define IMP_CEIKDOC_DTOR                0x1009288Cu
#define IMP_CEIKAPPUI_CTOR              0x1009289Cu
#define IMP_CEIKAPPUI_APP_RECT          0x100928ACu
#define IMP_CEIKAPPUI_EXIT              0x100928BCu
#define IMP_CAKNAPPUI_BASE_CONSTRUCT_L  0x10092C2Cu
#define IMP_CAKNAPPUI_SET_KEY_BLOCK     0x10092C3Cu
#define IMP_CAKNAPPUI_KEY_SOUNDS        0x10092C4Cu
#define IMP_CAKNKEYSOUND_PUSH_CTX_L     0x10092C5Cu
#define IMP_CAKNAPPUI_PREPARE_TO_EXIT   0x10092C6Cu
#define IMP_CAKNKEYSOUND_POP_CTX        0x10092C7Cu
#define IMP_CAKNAPPUI_DTOR              0x10092C8Cu
#define IMP_CAKNAPPUI_HANDLE_FG_L       0x10092C9Cu
#define IMP_BUILTIN_DELETE              0x10092DDCu
#define IMP_CBASE_NEW                   0x10092DECu
#define IMP_TBUFBASE16_CTOR             0x10092E0Cu
#define IMP_CLEANUPSTACK_POP            0x10092E5Cu
#define IMP_USER_TICK_COUNT             0x10092E8Cu
#define IMP_TDESC16_ATC                 0x10092EECu
#define IMP_USER_LEAVE                  0x1009310Cu
#define IMP_CBASE_NEW_L                 0x1009317Cu
#define IMP_CLEANUPSTACK_PUSH_L         0x1009318Cu
#define IMP_TRECT_CTOR                  0x100932ECu
#define IMP_TDESC16_PTR                 0x1009346Cu
#define IMP_TUID_EQ                     0x1009385Cu
#define IMP_CEIKEDWIN_CTOR              0x10093E2Cu
#define IMP_CEIKEDWIN_DTOR              0x10093E3Cu
#define IMP_CEIKEDWIN_CONSTRUCT_L       0x10093E4Cu
#define IMP_CEIKBORDER_SET_BORDER       0x10093E5Cu
#define IMP_CEIKEDWIN_SET_MARGINS       0x10093E6Cu
#define IMP_CEIKEDWIN_SET_INPUT_MODE    0x10093E7Cu
#define IMP_CEIKEDWIN_SET_AKN_FLAGS     0x10093E8Cu
#define IMP_CEIKEDWIN_ENABLE_CCPU_L     0x10093E9Cu
#define IMP_CEIKEDWIN_SET_OBSERVER      0x10093EACu
#define IMP_CEIKEDWIN_GET_TEXT_HBUF_L   0x10093EBCu
#define IMP_CEIKEDWIN_CANCEL_FEP        0x10093ECCu
#define IMP_CEIKEDWIN_OFFER_KEY_L       0x10093EDCu
#define IMP_CEIKEDWIN_CURSOR_POS        0x10093EECu
#define IMP_CEIKEDWIN_SET_TEXT_L        0x10093EFCu
#define IMP_CEIKEDWIN_SELECT_ALL_L      0x10093F0Cu
#define IMP_CEIKEDWIN_SET_SPEC_CHAR     0x10093F1Cu
#define IMP_CEIKEDWIN_SET_TEXT_LIMIT    0x10093F2Cu
#define IMP_CEIKEDWIN_SET_CURSOR_POS_L  0x10093F3Cu
#define IMP_CEIKEDWIN_SET_SELECTION_L   0x10093F4Cu
#define IMP_CEIKEDWIN_GET_TEXT          0x10093F5Cu
#define IMP_TMARGINS8_CTOR              0x100941ACu
#define IMP_HAL_GET                     0x1009425Cu

#define RODATA_GAME_UID_PTR             0x1009A0F4u

/* ================= Helpers ================= */

static uint32_t call_guest(Cpu *cpu, uint32_t target,
                           uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3) {
    uint32_t saved[5] = { cpu->r[0], cpu->r[1], cpu->r[2], cpu->r[3], cpu->r[14] };
    cpu->r[0] = r0;
    cpu->r[1] = r1;
    cpu->r[2] = r2;
    cpu->r[3] = r3;
    recomp_call(cpu, target);
    uint32_t ret = cpu->r[0];
    cpu->r[0] = saved[0];
    cpu->r[1] = saved[1];
    cpu->r[2] = saved[2];
    cpu->r[3] = saved[3];
    cpu->r[14] = saved[4];
    return ret;
}

static uint32_t call_guest_5(Cpu *cpu, uint32_t target,
                             uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3,
                             uint32_t stk0) {
    uint32_t saved[6] = { cpu->r[0], cpu->r[1], cpu->r[2], cpu->r[3], cpu->r[13], cpu->r[14] };
    uint32_t sp = cpu->r[13] - 4u;
    mem_w32(sp, stk0);
    cpu->r[13] = sp;
    cpu->r[0] = r0;
    cpu->r[1] = r1;
    cpu->r[2] = r2;
    cpu->r[3] = r3;
    recomp_call(cpu, target);
    uint32_t ret = cpu->r[0];
    cpu->r[0] = saved[0];
    cpu->r[1] = saved[1];
    cpu->r[2] = saved[2];
    cpu->r[3] = saved[3];
    cpu->r[13] = saved[4];
    cpu->r[14] = saved[5];
    return ret;
}

static uint32_t call_vtbl(Cpu *cpu, uint32_t obj, uint32_t vtbl_field_off, uint32_t slot_off,
                          uint32_t r1, uint32_t r2) {
    uint32_t vtbl = mem_r32(obj + vtbl_field_off);
    return call_guest(cpu, mem_r32(vtbl + slot_off), obj, r1, r2, 0);
}

static void delete_cbase(Cpu *cpu, uint32_t obj) {
    if (obj) call_vtbl(cpu, obj, 0u, 8u, 3u, 0u);
}

static int32_t trap_call_app(Cpu *cpu, uint32_t target,
                             uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3) {
    uint32_t saved_sp = cpu->r[13];
    uint32_t err_va = saved_sp - 4u;
    cpu->r[13] = err_va;
    TrapFrame *tf = hle_trap_push(cpu, err_va, err_va);
    if (setjmp(tf->env) == 0) {
        call_guest(cpu, target, r0, r1, r2, r3);
        hle_trap_pop(cpu);
        cpu->r[13] = saved_sp;
        return 0;
    } else {
        hle_trap_caught(cpu, tf);
        int32_t err = (int32_t)mem_r32(err_va);
        cpu->r[13] = saved_sp;
        return err;
    }
}

/* Shared N-Gage platform guard: checks GAMEUTILS@16 char[idx] != forbidden_ch */
static void show_device_error_and_leave(Cpu *cpu) {
    uint32_t env = call_guest(cpu, IMP_CCOEENV_STATIC, 0, 0, 0, 0);
    uint32_t line1 = call_guest(cpu, IMP_CCOEENV_ALLOC_RES16_LC, env, 0x5DED8075u, 0, 0);
    env = call_guest(cpu, IMP_CCOEENV_STATIC, 0, 0, 0, 0);
    uint32_t line2 = call_guest(cpu, IMP_CCOEENV_ALLOC_RES16_LC, env, 0x5DED8076u, 0, 0);
    env = call_guest(cpu, IMP_CCOEENV_STATIC, 0, 0, 0, 0);
    call_guest(cpu, IMP_CEIKONENV_ALERT_WIN, env, line1, line2, 0);
    call_guest(cpu, IMP_USER_LEAVE, (uint32_t)-1002, 0, 0, 0);
}

static void check_ngage_device_char_l(Cpu *cpu, uint32_t char_idx, uint16_t forbidden_ch) {
    uint32_t saved_sp = cpu->r[13];
    uint32_t buf_va = saved_sp - 0x14u;
    cpu->r[13] = buf_va;
    call_guest(cpu, IMP_TBUFBASE16_CTOR, buf_va, 5u, 0, 0);
    int32_t err = (int32_t)call_guest(cpu, IMP_GAMEUTILS_16, buf_va, 0, 0, 0);
    bool fail = (err != 0);
    if (!fail) {
        uint32_t ptr = call_guest(cpu, IMP_TDESC16_PTR, buf_va, 0, 0, 0);
        uint16_t ch = (uint16_t)(mem_r8(ptr + char_idx * 2u)
                               | ((uint16_t)mem_r8(ptr + char_idx * 2u + 1u) << 8));
        if (ch == forbidden_ch) fail = true;
    }
    if (fail) show_device_error_and_leave(cpu);
    cpu->r[13] = saved_sp;
}

static uint16_t edwin_char_before_cursor(Cpu *cpu, uint32_t edwin) {
    uint32_t hbuf = call_guest(cpu, IMP_CEIKEDWIN_GET_TEXT_HBUF_L, edwin, 0, 0, 0);
    int32_t pos = (int32_t)call_guest(cpu, IMP_CEIKEDWIN_CURSOR_POS, edwin, 0, 0, 0);
    uint32_t ptr = call_guest(cpu, IMP_TDESC16_ATC, hbuf, (uint32_t)(pos - 1), 0, 0);
    uint16_t ch = (uint16_t)(mem_r8(ptr) | ((uint16_t)mem_r8(ptr + 1u) << 8));
    call_guest(cpu, IMP_BUILTIN_DELETE, hbuf, 0, 0, 0);
    return ch;
}

static inline bool is_sentence_punct(uint16_t ch) {
    return ch == '!' || ch == '.' || ch == '?';
}

/* ================= CSnakesApplication ================= */

/* 0x1008A1E8: NewApplication() */
bool decomp_app_new_application(Cpu *cpu) {
    uint32_t obj = call_guest(cpu, IMP_CBASE_NEW, 0x22Cu, 0, 0, 0);
    if (obj) {
        call_guest(cpu, IMP_CEIKAPP_CTOR, obj, 0, 0, 0);
        mem_w32(obj, 0x1009BF90u);
    }
    cpu->r[0] = obj;
    return true;
}

/* 0x1008A220: CSnakesApplication::CreateDocumentL() */
bool decomp_app_create_document_l(Cpu *cpu) {
    uint32_t app = cpu->r[0];
    check_ngage_device_char_l(cpu, 0u, 'N');
    cpu->r[0] = call_guest(cpu, 0x1008A2D4u, app, 0, 0, 0);
    return true;
}

/* 0x1008A2C4: CSnakesApplication::AppDllUid() */
bool decomp_app_dll_uid(Cpu *cpu) {
    cpu->r[0] = mem_r32(RODATA_GAME_UID_PTR);
    return true;
}

/* ================= CSnakesDocument ================= */

/* 0x1008A2D4: CSnakesDocument::NewL */
bool decomp_doc_new_l(Cpu *cpu) {
    uint32_t doc = call_guest(cpu, 0x1008A2F0u, cpu->r[0], 0, 0, 0);
    call_guest(cpu, IMP_CLEANUPSTACK_POP, 0, 0, 0, 0);
    cpu->r[0] = doc;
    return true;
}

/* 0x1008A2F0: CSnakesDocument::NewLC */
bool decomp_doc_new_lc(Cpu *cpu) {
    uint32_t app = cpu->r[0];
    uint32_t doc = call_guest(cpu, IMP_CBASE_NEW_L, 0x24u, 0, 0, 0);
    if (doc) {
        call_guest(cpu, IMP_CEIKDOC_CTOR, doc, app, 0, 0);
        mem_w32(doc, 0x1009BEECu);
    }
    call_guest(cpu, IMP_CLEANUPSTACK_PUSH_L, doc, 0, 0, 0);
    call_guest(cpu, 0x1008A340u, doc, 0, 0, 0);
    cpu->r[0] = doc;
    return true;
}

/* 0x1008A340: CSnakesDocument::ConstructL */
bool decomp_doc_construct_l(Cpu *cpu) {
    check_ngage_device_char_l(cpu, 1u, 'O');
    return true;
}

/* 0x1008A3D4: CSnakesDocument::~CSnakesDocument */
bool decomp_doc_dtor(Cpu *cpu) {
    uint32_t doc = cpu->r[0];
    uint32_t flags = cpu->r[1];
    mem_w32(doc, 0x1009BEECu);
    cpu->r[0] = call_guest(cpu, IMP_CEIKDOC_DTOR, doc, flags, 0, 0);
    return true;
}

/* 0x1008A3E4: CSnakesDocument::CreateAppUiL */
bool decomp_doc_create_appui_l(Cpu *cpu) {
    check_ngage_device_char_l(cpu, 2u, 'T');
    uint32_t appui = call_guest(cpu, IMP_CBASE_NEW_L, 0x80u, 0, 0, 0);
    if (appui) {
        uint32_t env = call_guest(cpu, IMP_CCOEENV_STATIC, 0, 0, 0, 0);
        appui = call_guest(cpu, 0x1008A4A4u, appui, env + 0x20u, 0, 0);
    }
    cpu->r[0] = appui;
    return true;
}

/* ================= CSnakesAppUi ================= */

static void appui_write_vtables(uint32_t appui) {
    mem_w32(appui + 0x14u, 0x1009C5C4u);
    mem_w32(appui + 0x18u, 0x1009C628u);
    mem_w32(appui + 0x1Cu, 0x1009C618u);
    mem_w32(appui + 0x48u, 0x1009C5F8u);
    mem_w32(appui + 0x4Cu, 0x1009BBA4u);
    mem_w32(appui + 0x60u, 0x1009BB98u);
    mem_w32(appui + 0x00u, 0x1009BB20u);
}

/* 0x1008A4A4: CSnakesAppUi::CSnakesAppUi(RWsSession &) */
bool decomp_appui_ctor(Cpu *cpu) {
    uint32_t appui = cpu->r[0];
    uint32_t ws = cpu->r[1];
    call_guest(cpu, IMP_CEIKAPPUI_CTOR, appui, 0, 0, 0);
    appui_write_vtables(appui);
    mem_w32(appui + 0x74u, ws);
    mem_w32(appui + 0x64u, 0u);
    cpu->r[0] = appui;
    return true;
}

/* 0x1008A560: CSnakesAppUi::ConstructL() */
bool decomp_appui_construct_l(Cpu *cpu) {
    uint32_t appui = cpu->r[0];
    check_ngage_device_char_l(cpu, 3u, 'G');

    uint32_t saved_sp = cpu->r[13];
    uint32_t frame = saved_sp - 0x20u;
    cpu->r[13] = frame;

    uint32_t ram_va = frame;
    uint32_t rect_va = frame + 4u;
    mem_w32(ram_va, 0u);
    call_guest(cpu, IMP_HAL_GET, 0x10u, ram_va, 0, 0);
    if ((int32_t)mem_r32(ram_va) <= 6999999) {
        show_device_error_and_leave(cpu);
    }

    call_guest(cpu, IMP_CAKNAPPUI_BASE_CONSTRUCT_L, appui, 4u, 0, 0);
    call_guest(cpu, IMP_CAKNAPPUI_SET_KEY_BLOCK, appui, 1u, 0, 0);
    call_guest(cpu, IMP_CEIKAPPUI_APP_RECT, rect_va, appui, 0, 0);

    uint32_t container = call_guest(cpu, 0x1008AAACu, rect_va, 0, 0, 0);
    mem_w32(appui + 0x64u, container);
    call_guest(cpu, IMP_CCOECONTROL_WHOLE_SCREEN, container, 0, 0, 0);

    uint32_t obs = appui ? (appui + 0x60u) : 0u;
    uint32_t win = call_guest(cpu, IMP_CCOECONTROL_WINDOW, mem_r32(appui + 0x64u), 0, 0, 0);
    uint32_t view = call_guest(cpu, 0x100235D4u, obs, mem_r32(appui + 0x74u), win, 0);
    mem_w32(appui + 0x78u, view);
    mem_w32(appui + 0x6Cu, 0u);

    call_guest(cpu, IMP_CCOEAPPUI_ADD_TO_STACK_L, appui, mem_r32(appui + 0x64u), 0u, 0u);
    call_guest(cpu, IMP_CCOECONTROL_SET_FOCUS, mem_r32(appui + 0x64u), 1u, 0u, 0);

    uint32_t ks = call_guest(cpu, IMP_CAKNAPPUI_KEY_SOUNDS, appui, 0, 0, 0);
    mem_w32(appui + 0x68u, ks);
    call_guest(cpu, IMP_CAKNKEYSOUND_PUSH_CTX_L, ks, 0x08CC0116u, 0, 0);

    cpu->r[13] = saved_sp;
    return true;
}

/* 0x1008A6FC: CSnakesAppUi::PrepareToExit() */
bool decomp_appui_prepare_to_exit(Cpu *cpu) {
    uint32_t appui = cpu->r[0];
    call_guest(cpu, 0x10023F74u, mem_r32(appui + 0x78u), 0, 0, 0);
    call_guest(cpu, IMP_CAKNAPPUI_PREPARE_TO_EXIT, appui, 0, 0, 0);
    return true;
}

/* 0x1008A720: CSnakesAppUi::~CSnakesAppUi */
bool decomp_appui_dtor(Cpu *cpu) {
    uint32_t appui = cpu->r[0];
    uint32_t flags = cpu->r[1];
    appui_write_vtables(appui);

    call_guest(cpu, IMP_CAKNKEYSOUND_POP_CTX, mem_r32(appui + 0x68u), 0, 0, 0);
    call_guest(cpu, IMP_CCOEAPPUI_REMOVE_FROM_STACK, appui, mem_r32(appui + 0x64u), 0, 0);

    uint32_t edwin = mem_r32(appui + 0x6Cu);
    if (edwin) {
        call_guest(cpu, IMP_CCOEAPPUI_REMOVE_FROM_STACK, appui, edwin, 0, 0);
        delete_cbase(cpu, mem_r32(appui + 0x6Cu));
        mem_w32(appui + 0x6Cu, 0u);
    }

    delete_cbase(cpu, mem_r32(appui + 0x78u));
    mem_w32(appui + 0x78u, 0u);

    delete_cbase(cpu, mem_r32(appui + 0x64u));
    mem_w32(appui + 0x64u, 0u);

    cpu->r[0] = call_guest(cpu, IMP_CAKNAPPUI_DTOR, appui, flags, 0, 0);
    return true;
}

/* 0x1008A82C: CSnakesAppUi::HandleKeyEventL(const TKeyEvent &, TEventCode) */
bool decomp_appui_handle_key_event_l(Cpu *cpu) {
    uint32_t appui = cpu->r[0];
    uint32_t key_ev = cpu->r[1];
    uint32_t ev_type = cpu->r[2];

    if (mem_r32(appui + 0x6Cu) != 0u) {
        uint32_t editor_ctx = call_guest(cpu, 0x10024344u, mem_r32(appui + 0x78u), 0, 0, 0);
        mem_w32(appui + 0x70u, editor_ctx);
        uint32_t ctrl = call_vtbl(cpu, editor_ctx, 4u, 0x18u, 0, 0);
        if (ctrl && mem_r8(ctrl + 0xE4u) != 0u) {
            mem_w8(ctrl + 0x159u, 0u);
        }
        call_guest(cpu, IMP_CCOEAPPUI_REMOVE_FROM_STACK, appui, mem_r32(appui + 0x6Cu), 0, 0);
        delete_cbase(cpu, mem_r32(appui + 0x6Cu));
        mem_w32(appui + 0x6Cu, 0u);
    }

    if (ev_type == 3u) {
        call_guest(cpu, 0x100245DCu, mem_r32(appui + 0x78u), key_ev, 1u, 0);
    }
    if (ev_type == 2u) {
        call_guest(cpu, 0x100245DCu, mem_r32(appui + 0x78u), key_ev, 0u, 0);
        uint32_t editor_ctx = call_guest(cpu, 0x10024344u, mem_r32(appui + 0x78u), 0, 0, 0);
        mem_w32(appui + 0x70u, editor_ctx);
        if (editor_ctx && mem_r8(editor_ctx) != 0u) {
            uint32_t ctrl = call_vtbl(cpu, editor_ctx, 4u, 0x18u, 0, 0);
            if (ctrl) {
                uint32_t saved_sp = cpu->r[13];
                uint32_t rect_va = saved_sp - 0x10u;
                cpu->r[13] = rect_va;
                call_guest(cpu, IMP_TRECT_CTOR, rect_va, 0, 0, 0);
                call_vtbl(cpu, mem_r32(appui + 0x70u), 4u, 0x0Cu, rect_va, 0);

                uint32_t edwin;
                if (mem_r8(ctrl + 0x158u) != 0u) {
                    edwin = call_guest(cpu, 0x1008B428u, rect_va, 0, 0, 0);
                } else {
                    edwin = call_guest(cpu, 0x1008AB60u, rect_va, ctrl, 0, 0);
                }
                mem_w32(appui + 0x6Cu, edwin);
                call_vtbl(cpu, edwin, 0u, 0x8Cu, mem_r32(appui + 0x70u), 0);
                if (mem_r8(ctrl + 0xE4u) != 0u) {
                    mem_w8(ctrl + 0x159u, 1u);
                }
                call_guest(cpu, IMP_CCOEAPPUI_ADD_TO_STACK_L, appui, mem_r32(appui + 0x6Cu), 0u, 0u);
                cpu->r[13] = saved_sp;
            }
        }
    }

    cpu->r[0] = 1u;
    return true;
}

/* 0x1008A9C4: CSnakesAppUi::HandleCommandL(int) */
bool decomp_appui_handle_command_l(Cpu *cpu) {
    if (cpu->r[1] == 0x100u) {
        call_guest(cpu, 0x10023FC8u, mem_r32(cpu->r[0] + 0x78u), 0, 0, 0);
    }
    return true;
}

/* 0x1008A9D4: CSnakesAppUi::HandleForegroundEventL(int) */
bool decomp_appui_handle_fg_event_l(Cpu *cpu) {
    uint32_t appui = cpu->r[0];
    uint32_t fg = cpu->r[1];
    mem_w32(appui + 0x7Cu, fg);
    (void)trap_call_app(cpu, 0x100245F0u, mem_r32(appui + 0x78u), fg, 0, 0);
    call_guest(cpu, IMP_CAKNAPPUI_HANDLE_FG_L, appui, fg, 0, 0);
    return true;
}

/* 0x1008AA24: CSnakesAppUi::MCoeMessageObserver::HandleMessageReadyL */
static void appui_handle_msg_ready_l(Cpu *cpu, uint32_t appui, uint32_t uid_ptr) {
    if (call_guest(cpu, IMP_TUID_EQ, uid_ptr, RODATA_GAME_UID_PTR, 0, 0) != 0u) {
        (void)trap_call_app(cpu, 0x100245F0u, mem_r32(appui + 0x78u), 0u, 0, 0);
    }
}

bool decomp_appui_handle_msg_ready_l(Cpu *cpu) {
    appui_handle_msg_ready_l(cpu, cpu->r[0], cpu->r[1]);
    return true;
}

/* ================= CSnakesContainer ================= */

/* 0x1008AA78 */
bool decomp_container_ctor(Cpu *cpu) {
    uint32_t obj = cpu->r[0];
    call_guest(cpu, IMP_CCOECONTROL_CTOR, obj, 0, 0, 0);
    mem_w32(obj + 4u, 0x1009B43Cu);
    mem_w32(obj + 0u, 0x1009BDACu);
    cpu->r[0] = obj;
    return true;
}

/* 0x1008AAAC */
bool decomp_container_new_l(Cpu *cpu) {
    uint32_t obj = call_guest(cpu, 0x1008AAC8u, cpu->r[0], 0, 0, 0);
    call_guest(cpu, IMP_CLEANUPSTACK_POP, 0, 0, 0, 0);
    cpu->r[0] = obj;
    return true;
}

/* 0x1008AAC8 */
bool decomp_container_new_lc(Cpu *cpu) {
    uint32_t rect_va = cpu->r[0];
    uint32_t obj = call_guest(cpu, IMP_CBASE_NEW_L, 0x30u, 0, 0, 0);
    if (obj) obj = call_guest(cpu, 0x1008AA78u, obj, 0, 0, 0);
    call_guest(cpu, IMP_CLEANUPSTACK_PUSH_L, obj, 0, 0, 0);
    call_guest(cpu, 0x1008AB0Cu, obj, rect_va, 0, 0);
    cpu->r[0] = obj;
    return true;
}

/* 0x1008AB0C */
bool decomp_container_construct_l(Cpu *cpu) {
    uint32_t obj = cpu->r[0];
    uint32_t rect_va = cpu->r[1];
    call_guest(cpu, IMP_CCOECONTROL_CREATE_WIN_L, obj, 0, 0, 0);
    call_guest(cpu, IMP_CCOECONTROL_SET_RECT, obj, rect_va, 0, 0);
    call_vtbl(cpu, obj, 0u, 0x20u, 0, 0); /* ActivateL */
    return true;
}

/* 0x1008AB44 */
bool decomp_container_dtor(Cpu *cpu) {
    uint32_t obj = cpu->r[0];
    uint32_t flags = cpu->r[1];
    mem_w32(obj + 4u, 0x1009B43Cu);
    mem_w32(obj + 0u, 0x1009BDACu);
    cpu->r[0] = call_guest(cpu, IMP_CCOECONTROL_DTOR, obj, flags, 0, 0);
    return true;
}

/* ================= CSnakesEdwin (Text Input Editor) ================= */

static void edwin_write_vtables(uint32_t obj, uint32_t primary_vtbl) {
    mem_w32(obj + 0x04u, 0x1009B43Cu);
    mem_w32(obj + 0x34u, 0x1009C674u);
    mem_w32(obj + 0x38u, 0x1009C680u);
    mem_w32(obj + 0x3Cu, 0x1009C63Cu);
    mem_w32(obj + 0x40u, 0x1009C648u);
    mem_w32(obj + 0xC0u, 0x1009BA08u);
    mem_w32(obj + 0x00u, primary_vtbl);
}

/* 0x1008AB60 */
bool decomp_edwin_new_l(Cpu *cpu) {
    uint32_t obj = call_guest(cpu, 0x1008AB7Cu, cpu->r[0], cpu->r[1], 0, 0);
    call_guest(cpu, IMP_CLEANUPSTACK_POP, 0, 0, 0, 0);
    cpu->r[0] = obj;
    return true;
}

/* 0x1008AB7C */
bool decomp_edwin_new_lc(Cpu *cpu) {
    uint32_t rect_va = cpu->r[0];
    uint32_t ctrl = cpu->r[1];
    uint32_t obj = call_guest(cpu, IMP_CBASE_NEW_L, 0xD0u, 0, 0, 0);
    if (obj) obj = call_guest(cpu, 0x1008ABC8u, obj, 0, 0, 0);
    call_guest(cpu, IMP_CLEANUPSTACK_PUSH_L, obj, 0, 0, 0);
    call_guest(cpu, 0x1008ACA8u, obj, rect_va, ctrl, 0);
    cpu->r[0] = obj;
    return true;
}

/* 0x1008ABC8 */
bool decomp_edwin_ctor(Cpu *cpu) {
    uint32_t obj = cpu->r[0];
    call_guest(cpu, IMP_CEIKEDWIN_CTOR, obj, 0, 0, 0);
    edwin_write_vtables(obj, 0x1009B978u);
    mem_w8(obj + 0xC8u, 0u);
    mem_w8(obj + 0xC9u, 0u);
    cpu->r[0] = obj;
    return true;
}

/* 0x1008AC50 */
bool decomp_edwin_dtor(Cpu *cpu) {
    uint32_t obj = cpu->r[0];
    uint32_t flags = cpu->r[1];
    edwin_write_vtables(obj, 0x1009B978u);
    cpu->r[0] = call_guest(cpu, IMP_CEIKEDWIN_DTOR, obj, flags, 0, 0);
    return true;
}

/* 0x1008ACA8 */
bool decomp_edwin_construct_l(Cpu *cpu) {
    uint32_t obj = cpu->r[0];
    uint32_t rect_va = cpu->r[1];
    uint32_t ctrl = cpu->r[2];

    call_guest(cpu, IMP_CCOECONTROL_CREATE_WIN_L, obj, 0, 0, 0);
    uint32_t text_limit = mem_r32(ctrl + 0x154u);
    mem_w32(ctrl + 0x15Cu, 2u);
    call_guest_5(cpu, IMP_CEIKEDWIN_CONSTRUCT_L, obj, 0x020000F4u, 0xA0u, text_limit, 1u);
    call_guest(cpu, IMP_CCOECONTROL_SET_RECT, obj, rect_va, 0, 0);
    call_guest(cpu, IMP_CEIKBORDER_SET_BORDER, obj, 0u, 0, 0);

    uint32_t saved_sp = cpu->r[13];
    uint32_t m_va = saved_sp - 4u;
    cpu->r[13] = m_va;
    call_guest(cpu, IMP_TMARGINS8_CTOR, m_va, 0, 0, 0);
    mem_w8(m_va + 0u, 1u);
    mem_w8(m_va + 1u, 1u);
    mem_w8(m_va + 2u, 2u);
    mem_w8(m_va + 3u, 2u);
    call_guest(cpu, IMP_CEIKEDWIN_SET_MARGINS, obj, mem_r32(m_va), 0, 0);
    cpu->r[13] = saved_sp;

    call_guest(cpu, IMP_CEIKEDWIN_SET_INPUT_MODE, obj, 1u, 0, 0);
    call_guest(cpu, IMP_CEIKEDWIN_SET_AKN_FLAGS, obj, 0x16u, 0, 0);
    call_guest(cpu, IMP_CEIKEDWIN_ENABLE_CCPU_L, obj, 0u, 0, 0);
    call_guest(cpu, IMP_CCOECONTROL_SET_FOCUS, obj, 0u, 0u, 0);
    call_vtbl(cpu, obj, 0u, 0x10u, 0u, 0); /* MakeVisible(EFalse) */

    mem_w8(obj + 0xC8u, mem_r8(ctrl + 0x144u) ? 1u : 0u);
    call_guest(cpu, IMP_CEIKEDWIN_SET_OBSERVER, obj, obj ? (obj + 0xC0u) : 0u, 0, 0);
    call_vtbl(cpu, obj, 0u, 0x20u, 0, 0); /* ActivateL */
    return true;
}

/* 0x1008ADCC: CSnakesEdwin::OfferKeyEventL */
static uint32_t edwin_offer_key_event_l(Cpu *cpu, uint32_t edwin, uint32_t key_ev, uint32_t ev_type) {
    uint32_t ctx = mem_r32(edwin + 0xC4u);
    uint32_t ctrl = call_vtbl(cpu, ctx, 4u, 0x18u, 0, 0);
    uint32_t scan = mem_r32(key_ev + 4u);

    if (scan == 0x13u) return 1u;

    if (scan == 0x10u || scan == 0x11u) { /* Up / Down -> commit & close */
        if (ev_type != 2u) return 1u;
        uint32_t hbuf = call_guest(cpu, IMP_CEIKEDWIN_GET_TEXT_HBUF_L, edwin, 0, 0, 0);
        call_vtbl(cpu, mem_r32(edwin + 0xC4u), 4u, 0x14u, hbuf, 0);
        if (hbuf) call_guest(cpu, IMP_BUILTIN_DELETE, hbuf, 0, 0, 0);
        call_guest(cpu, IMP_CEIKEDWIN_CANCEL_FEP, edwin, 0, 0, 0);
        call_guest(cpu, IMP_CCOECONTROL_SET_FOCUS, edwin, 0u, 0u, 0);
        call_vtbl(cpu, edwin, 0u, 0x10u, 0u, 0);
        return 0u;
    }

    if (scan == 0xA4u || scan == 0xA5u) { /* Left / Right softkey */
        if (scan == 0xA4u) {
            if (ev_type == 2u && mem_r8(edwin + 0xC9u) == 0u) {
                uint32_t hbuf = call_guest(cpu, IMP_CEIKEDWIN_GET_TEXT_HBUF_L, edwin, 0, 0, 0);
                call_vtbl(cpu, mem_r32(edwin + 0xC4u), 4u, 0x14u, hbuf, 0);
                if (hbuf) call_guest(cpu, IMP_BUILTIN_DELETE, hbuf, 0, 0, 0);
            } else if (mem_r8(edwin + 0xC9u) != 0u) {
                call_guest(cpu, IMP_CCOECONTROL_DRAW_NOW, edwin, 0, 0, 0);
            }
        }
        if (ev_type != 2u) return 1u;
        if (scan == 0xA5u) {
            call_vtbl(cpu, mem_r32(edwin + 0xC4u), 4u, 0x14u, 0u, 0);
        }
        if (mem_r8(edwin + 0xC9u) == 0u) {
            call_guest(cpu, IMP_CEIKEDWIN_CANCEL_FEP, edwin, 0, 0, 0);
            call_guest(cpu, IMP_CCOECONTROL_SET_FOCUS, edwin, 0u, 0u, 0);
            call_vtbl(cpu, edwin, 0u, 0x10u, 0u, 0);
            return 0u;
        }
        call_guest(cpu, IMP_CEIKEDWIN_OFFER_KEY_L, edwin, key_ev, ev_type, 0);
        mem_w8(edwin + 0xC9u, 0u);
        call_guest(cpu, IMP_CCOECONTROL_DRAW_NOW, edwin, 0, 0, 0);
        return 1u;
    }

    if (scan == 0x7Fu) { /* Hash key: toggle numeric / case mode */
        if (ev_type == 3u) {
            mem_w32(edwin + 0xCCu, call_guest(cpu, IMP_USER_TICK_COUNT, 0, 0, 0, 0));
        } else if (ev_type == 2u) {
            uint32_t dt = call_guest(cpu, IMP_USER_TICK_COUNT, 0, 0, 0, 0) - mem_r32(edwin + 0xCCu);
            if (dt > 0x28u) {
                if (mem_r32(ctrl + 0x15Cu) != 0u) {
                    mem_w32(ctrl + 0x15Cu, 0u);
                } else {
                    uint16_t prev_ch = '/';
                    if ((int32_t)call_guest(cpu, IMP_CEIKEDWIN_CURSOR_POS, edwin, 0, 0, 0) > 0) {
                        prev_ch = edwin_char_before_cursor(cpu, edwin);
                    }
                    int32_t pos = (int32_t)call_guest(cpu, IMP_CEIKEDWIN_CURSOR_POS, edwin, 0, 0, 0);
                    mem_w32(ctrl + 0x15Cu, (pos == 0 || prev_ch == '.') ? 2u : 1u);
                }
            } else {
                uint16_t prev_ch = 0u;
                if ((int32_t)call_guest(cpu, IMP_CEIKEDWIN_CURSOR_POS, edwin, 0, 0, 0) > 0) {
                    prev_ch = edwin_char_before_cursor(cpu, edwin);
                }
                int32_t pos = (int32_t)call_guest(cpu, IMP_CEIKEDWIN_CURSOR_POS, edwin, 0, 0, 0);
                uint32_t cm = mem_r32(ctrl + 0x15Cu);
                if (pos == 0 || prev_ch == '.') {
                    if (cm == 2u) mem_w32(ctrl + 0x15Cu, 1u);
                    else if (cm == 1u) mem_w32(ctrl + 0x15Cu, 2u);
                } else {
                    if (cm == 3u) mem_w32(ctrl + 0x15Cu, 1u);
                    else if (cm == 1u) mem_w32(ctrl + 0x15Cu, 3u);
                }
            }
        }
    } else if (scan == 0x0Eu || scan == 0x0Fu) { /* Left / Right arrow */
        if (mem_r32(ctrl + 0x15Cu) != 0u) {
            if ((int32_t)call_guest(cpu, IMP_CEIKEDWIN_CURSOR_POS, edwin, 0, 0, 0) == 0) {
                mem_w32(ctrl + 0x15Cu, 2u);
            } else {
                uint16_t ch = edwin_char_before_cursor(cpu, edwin);
                if (is_sentence_punct(ch)) {
                    mem_w32(ctrl + 0x15Cu, 2u);
                } else if (mem_r32(ctrl + 0x15Cu) != 3u) {
                    mem_w32(ctrl + 0x15Cu, 1u);
                }
            }
        }
    } else if (scan == 1u) { /* Backspace */
        if (mem_r32(ctrl + 0x15Cu) != 0u) {
            if ((int32_t)call_guest(cpu, IMP_CEIKEDWIN_CURSOR_POS, edwin, 0, 0, 0) == 0) {
                mem_w32(ctrl + 0x15Cu, 2u);
            } else {
                uint16_t ch = edwin_char_before_cursor(cpu, edwin);
                mem_w32(ctrl + 0x15Cu, is_sentence_punct(ch) ? 2u : 1u);
            }
        }
    } else if (scan == 0x31u) { /* '1' key */
        call_guest(cpu, IMP_CEIKEDWIN_OFFER_KEY_L, edwin, key_ev, ev_type, 0);
        if (ev_type == 2u && mem_r32(ctrl + 0x15Cu) != 0u) {
            if ((int32_t)call_guest(cpu, IMP_CEIKEDWIN_CURSOR_POS, edwin, 0, 0, 0) == 0) {
                mem_w32(ctrl + 0x15Cu, 2u);
            } else {
                uint16_t ch = edwin_char_before_cursor(cpu, edwin);
                mem_w32(ctrl + 0x15Cu, is_sentence_punct(ch) ? 2u : 1u);
            }
        }
        return 1u;
    } else if (scan == 0x2Au) { /* '*' special char table */
        if (ev_type == 3u) mem_w8(edwin + 0xC9u, 1u);
    }

    call_guest(cpu, IMP_CEIKEDWIN_OFFER_KEY_L, edwin, key_ev, ev_type, 0);
    return 1u;
}

bool decomp_edwin_offer_key_event_l(Cpu *cpu) {
    cpu->r[0] = edwin_offer_key_event_l(cpu, cpu->r[0], cpu->r[1], cpu->r[2]);
    return true;
}

/* 0x1008B29C: MEikEdwinObserver::HandleEdwinEventL */
static void edwin_handle_event_l(Cpu *cpu, uint32_t edwin, int32_t ev_type) {
    uint32_t ctrl = call_vtbl(cpu, mem_r32(edwin + 0xC4u), 4u, 0x18u, 0, 0);
    if (ev_type < 0 || ev_type > 2) return;
    if (mem_r32(ctrl + 0x15Cu) == 0u) return;

    int32_t pos = (int32_t)call_guest(cpu, IMP_CEIKEDWIN_CURSOR_POS, edwin, 0, 0, 0);
    if (pos > 0) {
        uint16_t ch = edwin_char_before_cursor(cpu, edwin);
        if (is_sentence_punct(ch)) {
            mem_w32(ctrl + 0x15Cu, 2u);
        } else if (mem_r32(ctrl + 0x15Cu) == 2u) {
            mem_w32(ctrl + 0x15Cu, 1u);
        }
    } else if ((int32_t)call_guest(cpu, IMP_CEIKEDWIN_CURSOR_POS, edwin, 0, 0, 0) == 0) {
        mem_w32(ctrl + 0x15Cu, 2u);
    }
}

bool decomp_edwin_handle_event_l(Cpu *cpu) {
    edwin_handle_event_l(cpu, cpu->r[0], (int32_t)cpu->r[2]);
    return true;
}

/* 0x1008B370: CSnakesEdwin::StartEditingL(ctx) */
bool decomp_edwin_start_editing_l(Cpu *cpu) {
    uint32_t edwin = cpu->r[0];
    uint32_t ctx = cpu->r[1];
    mem_w32(edwin + 0xC4u, ctx);
    mem_w8(ctx, 0u);

    uint32_t saved_sp = cpu->r[13];
    uint32_t rect_va = saved_sp - 0x10u;
    cpu->r[13] = rect_va;
    call_guest(cpu, IMP_TRECT_CTOR, rect_va, 0, 0, 0);
    call_vtbl(cpu, mem_r32(edwin + 0xC4u), 4u, 0x0Cu, rect_va, 0);
    call_guest(cpu, IMP_CCOECONTROL_SET_RECT, edwin, rect_va, 0, 0);
    cpu->r[13] = saved_sp;

    if (mem_r8(edwin + 0xC8u) == 0u) {
        uint32_t txt = call_vtbl(cpu, mem_r32(edwin + 0xC4u), 4u, 0x10u, 0, 0);
        call_guest(cpu, IMP_CEIKEDWIN_SET_TEXT_L, edwin, txt, 0, 0);
        call_guest(cpu, IMP_CEIKEDWIN_SELECT_ALL_L, edwin, 0, 0, 0);
    }
    call_guest(cpu, IMP_CCOECONTROL_SET_FOCUS, edwin, 1u, 0u, 0);
    call_vtbl(cpu, edwin, 0u, 0x10u, 1u, 0); /* MakeVisible(ETrue) */
    call_guest(cpu, IMP_CCOECONTROL_DRAW_NOW, edwin, 0, 0, 0);
    return true;
}

/* ================= CSnakesDateEdwin (DD/MM/YYYY Numeric Editor) ================= */

/* 0x1008B428 */
bool decomp_date_edwin_new_l(Cpu *cpu) {
    uint32_t obj = call_guest(cpu, 0x1008B444u, cpu->r[0], 0, 0, 0);
    call_guest(cpu, IMP_CLEANUPSTACK_POP, 0, 0, 0, 0);
    cpu->r[0] = obj;
    return true;
}

/* 0x1008B444 */
bool decomp_date_edwin_new_lc(Cpu *cpu) {
    uint32_t rect_va = cpu->r[0];
    uint32_t obj = call_guest(cpu, IMP_CBASE_NEW_L, 0xD4u, 0, 0, 0);
    if (obj) obj = call_guest(cpu, 0x1008B488u, obj, 0, 0, 0);
    call_guest(cpu, IMP_CLEANUPSTACK_PUSH_L, obj, 0, 0, 0);
    call_guest(cpu, 0x1008B558u, obj, rect_va, 0, 0);
    cpu->r[0] = obj;
    return true;
}

/* 0x1008B488 */
bool decomp_date_edwin_ctor(Cpu *cpu) {
    uint32_t obj = cpu->r[0];
    call_guest(cpu, 0x1008ABC8u, obj, 0, 0, 0);
    edwin_write_vtables(obj, 0x1009BE5Cu);
    mem_w32(obj + 0xD0u, 0u);
    cpu->r[0] = obj;
    return true;
}

/* 0x1008B500 */
bool decomp_date_edwin_dtor(Cpu *cpu) {
    uint32_t obj = cpu->r[0];
    uint32_t flags = cpu->r[1];
    edwin_write_vtables(obj, 0x1009BE5Cu);
    cpu->r[0] = call_guest(cpu, 0x1008AC50u, obj, flags, 0, 0);
    return true;
}

/* 0x1008B558 */
bool decomp_date_edwin_construct_l(Cpu *cpu) {
    uint32_t obj = cpu->r[0];
    uint32_t rect_va = cpu->r[1];
    call_guest(cpu, IMP_CCOECONTROL_CREATE_WIN_L, obj, 0, 0, 0);
    call_guest_5(cpu, IMP_CEIKEDWIN_CONSTRUCT_L, obj, 0x020004F4u, 0xA0u, 0x1Eu, 1u);
    call_guest(cpu, IMP_CCOECONTROL_SET_RECT, obj, rect_va, 0, 0);
    call_guest(cpu, IMP_CEIKEDWIN_SET_INPUT_MODE, obj, 2u, 0, 0);
    call_guest(cpu, IMP_CEIKEDWIN_SET_AKN_FLAGS, obj, 0x16u, 0, 0);
    call_guest(cpu, IMP_CEIKEDWIN_ENABLE_CCPU_L, obj, 0u, 0, 0);
    call_guest(cpu, IMP_CEIKEDWIN_SET_SPEC_CHAR, obj, 0u, 0, 0);
    call_guest(cpu, IMP_CCOECONTROL_SET_FOCUS, obj, 0u, 0u, 0);
    call_vtbl(cpu, obj, 0u, 0x10u, 0u, 0);
    call_vtbl(cpu, obj, 0u, 0x20u, 0, 0);
    return true;
}

/* 0x1008B614 */
bool decomp_date_edwin_start_editing_l(Cpu *cpu) {
    uint32_t obj = cpu->r[0];
    uint32_t ctx = cpu->r[1];
    mem_w32(obj + 0xC4u, ctx);
    call_guest(cpu, IMP_CEIKEDWIN_SET_INPUT_MODE, obj, 2u, 0, 0);
    mem_w8(mem_r32(obj + 0xC4u), 0u);

    uint32_t saved_sp = cpu->r[13];
    uint32_t rect_va = saved_sp - 0x10u;
    cpu->r[13] = rect_va;
    call_guest(cpu, IMP_TRECT_CTOR, rect_va, 0, 0, 0);
    call_vtbl(cpu, mem_r32(obj + 0xC4u), 4u, 0x0Cu, rect_va, 0);
    call_guest(cpu, IMP_CCOECONTROL_SET_RECT, obj, rect_va, 0, 0);
    cpu->r[13] = saved_sp;

    call_guest(cpu, IMP_CEIKEDWIN_SET_TEXT_LIMIT, obj, 10u, 0, 0);
    uint32_t txt = call_vtbl(cpu, mem_r32(obj + 0xC4u), 4u, 0x10u, 0, 0);
    call_guest(cpu, IMP_CEIKEDWIN_SET_TEXT_L, obj, txt, 0, 0);
    call_guest(cpu, IMP_CEIKEDWIN_SET_CURSOR_POS_L, obj, 0u, 0u, 0);
    call_guest(cpu, IMP_CEIKEDWIN_SET_SELECTION_L, obj, 0u, 1u, 0);
    call_guest(cpu, IMP_CCOECONTROL_SET_FOCUS, obj, 1u, 0u, 0);
    call_vtbl(cpu, obj, 0u, 0x10u, 1u, 0);
    call_guest(cpu, IMP_CCOECONTROL_DRAW_NOW, obj, 0, 0, 0);
    return true;
}

/* 0x1008B6F0: CSnakesDateEdwin::OfferKeyEventL */
bool decomp_date_edwin_offer_key_event_l(Cpu *cpu) {
    uint32_t obj = cpu->r[0];
    uint32_t key_ev = cpu->r[1];
    uint32_t ev_type = cpu->r[2];

    uint32_t saved_sp = cpu->r[13];
    uint32_t buf_va = saved_sp - 0x1Cu;
    cpu->r[13] = buf_va;
    call_guest(cpu, IMP_TBUFBASE16_CTOR, buf_va, 10u, 0, 0);

    uint32_t res = 1u;
    uint32_t scan = mem_r32(key_ev + 4u);
    if (scan != 1u) {
        res = edwin_offer_key_event_l(cpu, obj, key_ev, ev_type);
        if (res == 1u && ev_type == 2u) {
            call_guest(cpu, IMP_CEIKEDWIN_GET_TEXT, obj, buf_va, 0, 0);
            int32_t len = (int32_t)(mem_r32(buf_va) & 0x0FFFFFFFu);
            if (mem_r32(key_ev + 4u) == 0x0Eu) {
                int32_t pos = (int32_t)call_guest(cpu, IMP_CEIKEDWIN_CURSOR_POS, obj, 0, 0, 0);
                int32_t next_pos = (pos > 0)
                    ? ((int32_t)call_guest(cpu, IMP_CEIKEDWIN_CURSOR_POS, obj, 0, 0, 0) - 1)
                    : (len - 1);
                call_guest(cpu, IMP_CEIKEDWIN_SET_CURSOR_POS_L, obj, (uint32_t)next_pos, 0u, 0);
            }
            int32_t pos = (int32_t)call_guest(cpu, IMP_CEIKEDWIN_CURSOR_POS, obj, 0, 0, 0);
            if (pos == 2 || (int32_t)call_guest(cpu, IMP_CEIKEDWIN_CURSOR_POS, obj, 0, 0, 0) == 5) {
                int32_t cur = (int32_t)call_guest(cpu, IMP_CEIKEDWIN_CURSOR_POS, obj, 0, 0, 0);
                int32_t skip = (mem_r32(key_ev + 4u) == 0x0Eu) ? (cur - 1) : (cur + 1);
                call_guest(cpu, IMP_CEIKEDWIN_SET_CURSOR_POS_L, obj, (uint32_t)skip, 0u, 0);
            }
            pos = (int32_t)call_guest(cpu, IMP_CEIKEDWIN_CURSOR_POS, obj, 0, 0, 0);
            if (pos < len && (int32_t)call_guest(cpu, IMP_CEIKEDWIN_CURSOR_POS, obj, 0, 0, 0) >= 0) {
                int32_t a = (int32_t)call_guest(cpu, IMP_CEIKEDWIN_CURSOR_POS, obj, 0, 0, 0);
                int32_t b = (int32_t)call_guest(cpu, IMP_CEIKEDWIN_CURSOR_POS, obj, 0, 0, 0) + 1;
                call_guest(cpu, IMP_CEIKEDWIN_SET_SELECTION_L, obj, (uint32_t)a, (uint32_t)b, 0);
            }
        }
    }

    cpu->r[13] = saved_sp;
    cpu->r[0] = res;
    return true;
}

/* ================= MI Thunks ================= */

/* 0x10094CB4: r0 -= 0xC0 -> 0x1008B29C */
bool decomp_edwin_handle_event_l_thunk(Cpu *cpu) {
    edwin_handle_event_l(cpu, cpu->r[0] - 0xC0u, (int32_t)cpu->r[2]);
    return true;
}

/* 0x10094FF4: r0 -= 0x4C -> 0x1008AA24 */
bool decomp_appui_handle_msg_ready_thunk(Cpu *cpu) {
    appui_handle_msg_ready_l(cpu, cpu->r[0] - 0x4Cu, cpu->r[1]);
    return true;
}

/* 0x100950C4: r0 -= 0x60 -> 0x1008A71C -> CEikAppUi::Exit() */
bool decomp_appui_exit_thunk(Cpu *cpu) {
    call_guest(cpu, IMP_CEIKAPPUI_EXIT, cpu->r[0] - 0x60u, 0, 0, 0);
    return true;
}
