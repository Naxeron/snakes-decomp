#ifndef SNAKES_DECOMP_APP_SHELL_H
#define SNAKES_DECOMP_APP_SHELL_H

#include "snakes_types.h"
#include "../runtime/cpu.h"

/* Module 11A: App Shell — CSnakesApplication, CSnakesDocument, CSnakesAppUi,
 * CSnakesContainer, CSnakesEdwin, CSnakesDateEdwin (0x1008A1E8..0x1008B840 + 3 MI thunks, 39 entries) */
bool decomp_app_new_application(Cpu *cpu);          /* 0x1008A1E8 */
bool decomp_app_create_document_l(Cpu *cpu);        /* 0x1008A220 */
bool decomp_app_dll_uid(Cpu *cpu);                  /* 0x1008A2C4 */
bool decomp_doc_new_l(Cpu *cpu);                    /* 0x1008A2D4 */
bool decomp_doc_new_lc(Cpu *cpu);                   /* 0x1008A2F0 */
bool decomp_doc_construct_l(Cpu *cpu);              /* 0x1008A340 */
bool decomp_doc_dtor(Cpu *cpu);                     /* 0x1008A3D4 */
bool decomp_doc_create_appui_l(Cpu *cpu);           /* 0x1008A3E4 */
bool decomp_appui_ctor(Cpu *cpu);                   /* 0x1008A4A4 */
bool decomp_appui_construct_l(Cpu *cpu);            /* 0x1008A560 */
bool decomp_appui_prepare_to_exit(Cpu *cpu);        /* 0x1008A6FC */
bool decomp_appui_dtor(Cpu *cpu);                   /* 0x1008A720 */
bool decomp_appui_handle_key_event_l(Cpu *cpu);     /* 0x1008A82C */
bool decomp_appui_handle_command_l(Cpu *cpu);       /* 0x1008A9C4 */
bool decomp_appui_handle_fg_event_l(Cpu *cpu);      /* 0x1008A9D4 */
bool decomp_appui_handle_msg_ready_l(Cpu *cpu);     /* 0x1008AA24 */
bool decomp_container_ctor(Cpu *cpu);               /* 0x1008AA78 */
bool decomp_container_new_l(Cpu *cpu);              /* 0x1008AAAC */
bool decomp_container_new_lc(Cpu *cpu);             /* 0x1008AAC8 */
bool decomp_container_construct_l(Cpu *cpu);        /* 0x1008AB0C */
bool decomp_container_dtor(Cpu *cpu);               /* 0x1008AB44 */
bool decomp_edwin_new_l(Cpu *cpu);                  /* 0x1008AB60 */
bool decomp_edwin_new_lc(Cpu *cpu);                 /* 0x1008AB7C */
bool decomp_edwin_ctor(Cpu *cpu);                   /* 0x1008ABC8 */
bool decomp_edwin_dtor(Cpu *cpu);                   /* 0x1008AC50 */
bool decomp_edwin_construct_l(Cpu *cpu);            /* 0x1008ACA8 */
bool decomp_edwin_offer_key_event_l(Cpu *cpu);      /* 0x1008ADCC */
bool decomp_edwin_handle_event_l(Cpu *cpu);         /* 0x1008B29C */
bool decomp_edwin_start_editing_l(Cpu *cpu);        /* 0x1008B370 */
bool decomp_date_edwin_new_l(Cpu *cpu);             /* 0x1008B428 */
bool decomp_date_edwin_new_lc(Cpu *cpu);            /* 0x1008B444 */
bool decomp_date_edwin_ctor(Cpu *cpu);              /* 0x1008B488 */
bool decomp_date_edwin_dtor(Cpu *cpu);              /* 0x1008B500 */
bool decomp_date_edwin_construct_l(Cpu *cpu);       /* 0x1008B558 */
bool decomp_date_edwin_start_editing_l(Cpu *cpu);   /* 0x1008B614 */
bool decomp_date_edwin_offer_key_event_l(Cpu *cpu); /* 0x1008B6F0 */
bool decomp_edwin_handle_event_l_thunk(Cpu *cpu);   /* 0x10094CB4 */
bool decomp_appui_handle_msg_ready_thunk(Cpu *cpu); /* 0x10094FF4 */
bool decomp_appui_exit_thunk(Cpu *cpu);             /* 0x100950C4 -> 0x1008A71C */

#endif /* SNAKES_DECOMP_APP_SHELL_H */
