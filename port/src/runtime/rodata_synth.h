#ifndef SNAKES_RODATA_SYNTH_H
#define SNAKES_RODATA_SYNTH_H

#include <stdint.h>

/*
 * Builds a clean-room synthetic guest code/rodata image (0x9D068 bytes mapped at
 * 0x10000000) containing only the C++ vtable dispatch tables, internal engine
 * path/format literals, UI vertex-index arrays, and HLE IAT thunk entries.
 *
 * Used when running from non-N-Gage Symbian releases (e.g. S60 3rd / S60 2nd
 * Edition .sis packages) that do not contain the original N-Gage 6r45_1.app.
 */
void rodata_synth_populate(uint8_t *code_mem, uint32_t code_size);

#define SYNTH_CODE_SIZE 0x9D068u
#define SYNTH_TEXT_SIZE 0x9C708u
#define SYNTH_IAT_COUNT 598u

#endif
