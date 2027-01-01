#ifndef SNAKES_DECOMP_PARTICLES_H
#define SNAKES_DECOMP_PARTICLES_H

#include <stdbool.h>
#include "../runtime/cpu.h"

/* CExplosion (0x1006A0C4..0x1006B41F) */
bool decomp_explosion_ctor(Cpu *cpu);       /* 0x1006A0C4 */
bool decomp_explosion_dtor(Cpu *cpu);       /* 0x1006AC00 */
bool decomp_explosion_update(Cpu *cpu);     /* 0x1006ACE4 */
bool decomp_explosion_draw(Cpu *cpu);       /* 0x1006AF14 */

/* CSparkFX (0x1006B420..0x1006C173) */
bool decomp_sparkfx_ctor(Cpu *cpu);         /* 0x1006B420 */
bool decomp_sparkfx_dtor(Cpu *cpu);         /* 0x1006BC7C */
bool decomp_sparkfx_spawn(Cpu *cpu);        /* 0x1006BD10 */
bool decomp_sparkfx_update(Cpu *cpu);       /* 0x1006BD74 */
bool decomp_sparkfx_draw(Cpu *cpu);         /* 0x1006C004 */

#endif /* SNAKES_DECOMP_PARTICLES_H */
