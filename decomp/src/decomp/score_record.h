#ifndef SNAKES_DECOMP_SCORE_RECORD_H
#define SNAKES_DECOMP_SCORE_RECORD_H

#include <stdbool.h>
#include "../runtime/cpu.h"

/* TScoreRecord (0x1007D9FC..0x1007DD14) */
bool decomp_score_rec_ctor_default(Cpu *cpu);       /* 0x1007D9FC */
bool decomp_score_rec_ctor(Cpu *cpu);               /* 0x1007DA4C */
bool decomp_score_rec_assign(Cpu *cpu);             /* 0x1007DAB4 */
bool decomp_score_rec_reset(Cpu *cpu);              /* 0x1007DAD8 */
bool decomp_score_rec_clear_subs(Cpu *cpu);         /* 0x1007DB04 */
bool decomp_score_rec_get_value(Cpu *cpu);          /* 0x1007DB58 */
bool decomp_score_rec_get_name(Cpu *cpu);           /* 0x1007DB68 */
bool decomp_score_rec_get_rank(Cpu *cpu);           /* 0x1007DB80 */
bool decomp_score_rec_set_entry(Cpu *cpu);          /* 0x1007DB90 */
bool decomp_score_rec_externalize_l(Cpu *cpu);      /* 0x1007DBD8 */
bool decomp_score_rec_internalize_l(Cpu *cpu);      /* 0x1007DC80 */

#endif /* SNAKES_DECOMP_SCORE_RECORD_H */
