#include "audio_groove.h"
#include "scene3d.h"
#include "../audio/audio_hq.h"
#include "../runtime/mem.h"
#include "../runtime/hle.h"
#include "../runtime/hooks.h"
#include "../runtime/symbian.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

/* =========================================================================
 * 1. IMA ADPCM Decoder (0x1008ED80 / 0x1008ED88)
 *    High nibble first, low nibble second; when reset != 0, initial step=0.
 * ========================================================================= */
static const int32_t kAdpcmIndexTable[16] = {
    -1, -1, -1, -1, 2, 4, 6, 8,
    -1, -1, -1, -1, 2, 4, 6, 8
};

static const int32_t kAdpcmStepTable[89] = {
       7,     8,     9,    10,    11,    12,    13,    14,
      16,    17,    19,    21,    23,    25,    28,    31,
      34,    37,    41,    45,    50,    55,    60,    66,
      73,    80,    88,    97,   107,   118,   130,   143,
     157,   173,   190,   209,   230,   253,   279,   307,
     337,   371,   408,   449,   494,   544,   598,   658,
     724,   796,   876,   963,  1060,  1166,  1282,  1411,
    1552,  1707,  1878,  2066,  2272,  2499,  2749,  3024,
    3327,  3660,  4026,  4428,  4871,  5358,  5894,  6484,
    7132,  7845,  8630,  9493, 10442, 11487, 12635, 13899,
   15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
   32767
};

static inline int32_t adpcm_decode_nibble(uint32_t code, int32_t *pred_io, int32_t *idx_io, int32_t *step_io) {
    int32_t step = *step_io;
    int32_t diff = step >> 3;
    int32_t idx  = *idx_io + kAdpcmIndexTable[code];
    if (idx < 0)  idx = 0;
    if (idx > 88) idx = 88;
    if (code & 4u) diff += step;
    if (code & 2u) diff += (step >> 1);
    if (code & 1u) diff += (step >> 2);
    int32_t pred = *pred_io;
    if (code & 8u) pred -= diff;
    else           pred += diff;
    if (pred >= 0x8000)  pred = 0x7FFF;
    if (pred < -0x8000)  pred = -0x8000;
    *pred_io = pred;
    *idx_io  = idx;
    *step_io = kAdpcmStepTable[idx];
    return pred;
}

void adpcm_decode(const uint8_t *src, int16_t *dst, int32_t num_samples, TAdpcmState *state, uint8_t reset) {
    if (num_samples == 0) return;
    int32_t pairs = num_samples >> 1;
    int32_t idx, step;
    if (reset == 0) {
        idx  = state->step_index;
        step = kAdpcmStepTable[idx];
    } else {
        idx  = 0;
        step = 0; /* Exact original behavior at 0x1008EDB8 */
    }
    int32_t pred = state->prev_sample;
    for (int32_t i = 0; i < pairs; i++) {
        uint8_t byte = src[i];
        int32_t s0 = adpcm_decode_nibble((uint32_t)(byte >> 4), &pred, &idx, &step);
        int32_t s1 = adpcm_decode_nibble((uint32_t)(byte & 0x0Fu), &pred, &idx, &step);
        dst[i * 2 + 0] = (int16_t)s0;
        dst[i * 2 + 1] = (int16_t)s1;
    }
    state->prev_sample = (int16_t)pred;
    state->step_index  = (uint8_t)idx;
}

/* =========================================================================
 * 2. Helper Utilities for Symbian Descriptors, RNG & TickCount
 * ========================================================================= */
static inline uint32_t sym_tick_count(void) {
    return (uint32_t)((rt_now_us() * 64ull) / 1000000ull);
}

static inline int32_t sym_math_rand(uint32_t seed_addr) {
    uint64_t seed = ((uint64_t)mem_r32(seed_addr + 4) << 32) | mem_r32(seed_addr);
    seed = seed * 214013ull + 2531011ull;
    mem_w32(seed_addr + 0, (uint32_t)(seed & 0xFFFFFFFFu));
    mem_w32(seed_addr + 4, (uint32_t)(seed >> 32));
    return (int32_t)((seed >> 16) & 0x7FFFFFFFu);
}

static inline void des8_from_regs(uint32_t w0, uint32_t w1, uint32_t w2, uint32_t *out_ptr, uint32_t *out_len) {
    uint32_t type = w0 >> 28;
    *out_len = w0 & DES_LEN_MASK;
    if (type == DES_PTRC)          *out_ptr = w1;
    else if (type == DES_PTR)      *out_ptr = w2;
    else if (type == DES_BUFC_PTR) *out_ptr = w2 + 4u;
    else                           *out_ptr = w2;
}

static void csample_dtor(uint32_t sample_addr, uint32_t delete_flag) {
    CSample *s = GUEST_PTR(CSample, sample_addr);
    s->vtable = VTABLE_CSAMPLE;
    if (s->iScaledPcmPtr) {
        guest_free(s->iScaledPcmPtr);
        s->iScaledPcmPtr = 0;
    }
    if (s->iOrigPcmPtr) {
        guest_free(s->iOrigPcmPtr);
        s->iOrigPcmPtr = 0;
        s->iVolApplied = 0;
    }
    if (delete_flag & 1u) guest_free(sample_addr);
}

/* =========================================================================
 * 3. CGroovelet (0x1008F598..0x1008F728)
 * ========================================================================= */
static uint32_t groovelet_new_l(uint32_t count) {
    uint32_t addr = guest_alloc_zero(sizeof(CGroovelet));
    CGroovelet *g = GUEST_PTR(CGroovelet, addr);
    g->vtable  = VTABLE_CGROOVELET;
    g->iCount  = count;
    g->iCursor = 0;
    g->iSamples = guest_alloc(count * 4u);
    return addr;
}

static void groovelet_dtor(uint32_t addr, uint32_t delete_flag) {
    CGroovelet *g = GUEST_PTR(CGroovelet, addr);
    g->vtable = VTABLE_CGROOVELET;
    if (g->iSamples) guest_free(g->iSamples);
    g->iSamples = 0;
    g->iCount   = 0;
    g->iCursor  = 0;
    if (delete_flag & 1u) guest_free(addr);
}

static uint32_t groovelet_next_sample(uint32_t addr) {
    CGroovelet *g = GUEST_PTR(CGroovelet, addr);
    if (g->iCursor >= g->iCount) g->iCursor = 0;
    uint32_t sample = mem_r32(g->iSamples + g->iCursor * 4u);
    g->iCursor++;
    return sample;
}

static void groovelet_set_sample(uint32_t addr, uint32_t idx, uint32_t sample) {
    CGroovelet *g = GUEST_PTR(CGroovelet, addr);
    if (g->iCursor < g->iCount) {
        mem_w32(g->iSamples + idx * 4u, sample);
    }
}

static void groovelet_fill_sample(uint32_t addr, uint32_t sample) {
    CGroovelet *g = GUEST_PTR(CGroovelet, addr);
    for (uint32_t i = 0; i < g->iCount; i++) {
        mem_w32(g->iSamples + i * 4u, sample);
    }
}

/* =========================================================================
 * 4. CGrooveState (0x1008F72C..0x1008F7A4)
 * ========================================================================= */
static void groovestate_ctor(uint32_t addr) {
    CGrooveState *st = GUEST_PTR(CGrooveState, addr);
    st->vtable = VTABLE_CGROOVESTATE;
    memset(st->iNextState, 0, sizeof(st->iNextState));
}

static void groovestate_fill_range(uint32_t addr, uint32_t start, uint32_t end, uint8_t state_id) {
    if (start > end) return;
    CGrooveState *st = GUEST_PTR(CGrooveState, addr);
    for (uint32_t i = start; i <= end; i++) {
        st->iNextState[i] = state_id;
    }
}

/* =========================================================================
 * 5. CGrooveChannel (0x1008F7A8..0x1008FBE0)
 * ========================================================================= */
static uint32_t groovech_new_l(uint32_t num_groovelets, uint32_t rand_seed_ptr) {
    uint32_t addr = guest_alloc_zero(sizeof(CGrooveChannel));
    CGrooveChannel *ch = GUEST_PTR(CGrooveChannel, addr);
    ch->vtable         = VTABLE_CGROOVECHANNEL;
    ch->iMode          = 3; /* Markov state machine */
    ch->iRandSeedPtr   = rand_seed_ptr;
    ch->iNumGroovelets = num_groovelets;
    ch->iGroovelets    = guest_alloc_zero(num_groovelets * 4u);
    return addr;
}

static void groovech_dtor(uint32_t addr, uint32_t delete_flag) {
    CGrooveChannel *ch = GUEST_PTR(CGrooveChannel, addr);
    ch->vtable = VTABLE_CGROOVECHANNEL;
    for (uint32_t i = 0; i < ch->iNumGroovelets; i++) {
        uint32_t gl = mem_r32(ch->iGroovelets + i * 4u);
        if (gl) {
            groovelet_dtor(gl, 3);
            mem_w32(ch->iGroovelets + i * 4u, 0);
        }
    }
    if (ch->iGroovelets) {
        guest_free(ch->iGroovelets);
        ch->iGroovelets = 0;
    }
    if (ch->iStates) {
        guest_free(ch->iStates - 4u);
        ch->iStates = 0;
    }
    if (delete_flag & 1u) guest_free(addr);
}

static uint32_t groovech_alloc_states(uint32_t addr, uint32_t count) {
    CGrooveChannel *ch = GUEST_PTR(CGrooveChannel, addr);
    ch->iNumStates = count;
    ch->iCurState  = 0;
    uint32_t raw = guest_alloc_zero(count * sizeof(CGrooveState) + 4u);
    mem_w32(raw, count);
    uint32_t arr = raw + 4u;
    for (uint32_t i = 0; i < count; i++) {
        groovestate_ctor(arr + i * sizeof(CGrooveState));
    }
    ch->iStates = arr;
    return arr;
}

static uint32_t groovech_create_groovelet(uint32_t addr, uint32_t idx, uint32_t len) {
    CGrooveChannel *ch = GUEST_PTR(CGrooveChannel, addr);
    if (idx >= ch->iNumGroovelets) return 0;
    uint32_t gl = groovelet_new_l(len);
    mem_w32(ch->iGroovelets + idx * 4u, gl);
    return gl;
}

static uint32_t groovech_next_sample(uint32_t addr, uint32_t master_addr) {
    CGrooveChannel *ch = GUEST_PTR(CGrooveChannel, addr);
    if (master_addr != 0) {
        CGrooveChannel *master = GUEST_PTR(CGrooveChannel, master_addr);
        if (master->iMasterTicked == 0) {
            ch->iPendingRefill = 1;
            return 0;
        }
    } else {
        ch->iMasterTicked = 1;
    }
    ch->iPendingRefill = 0;

    uint32_t gl_addr = mem_r32(ch->iGroovelets + ch->iCurGroovelet * 4u);
    CGroovelet *gl = GUEST_PTR(CGroovelet, gl_addr);
    if (gl->iCursor == gl->iCount) {
        switch (ch->iMode) {
            case 0:
                ch->iCurGroovelet++;
                if (ch->iCurGroovelet >= ch->iNumGroovelets) ch->iCurGroovelet = 0;
                break;
            case 1: {
                int32_t r = sym_math_rand(ch->iRandSeedPtr);
                if (r < 0) r = -r;
                ch->iCurGroovelet = (uint32_t)r % ch->iNumGroovelets;
                break;
            }
            case 2:
                ch->iCurGroovelet = ch->iFixedGroovelet;
                break;
            case 3: {
                int32_t r = sym_math_rand(ch->iRandSeedPtr);
                if (r < 0) r = -r;
                uint32_t bucket = (uint32_t)(r % 20);
                if (ch->iCurState >= ch->iNumStates) ch->iCurState %= ch->iNumStates;
                CGrooveState *st = GUEST_PTR(CGrooveState, ch->iStates + ch->iCurState * sizeof(CGrooveState));
                ch->iCurState = st->iNextState[bucket];
                if (ch->iCurState >= ch->iNumStates) ch->iCurState %= ch->iNumStates;
                CGrooveState *next_st = GUEST_PTR(CGrooveState, ch->iStates + ch->iCurState * sizeof(CGrooveState));
                ch->iCurGroovelet = next_st->iGrooveletIdx;
                break;
            }
            default:
                break;
        }
        gl_addr = mem_r32(ch->iGroovelets + ch->iCurGroovelet * 4u);
    }
    return groovelet_next_sample(gl_addr);
}

static void groovech_reset(uint32_t addr) {
    CGrooveChannel *ch = GUEST_PTR(CGrooveChannel, addr);
    ch->iCurState      = 0;
    ch->iCurGroovelet  = 0;
    ch->iMasterTicked  = 0;
    ch->iPendingRefill = 0;
}

/* =========================================================================
 * 6. CSampleBank (0x10091D08..0x10092378)
 * ========================================================================= */
static uint32_t samplebank_find_cstr(uint32_t bank_addr, const char *name) {
    CSampleBank *bank = GUEST_PTR(CSampleBank, bank_addr);
    for (int32_t i = 0; i < bank->iCount; i++) {
        uint32_t naddr = mem_r32(bank->iNames + (uint32_t)i * 4u);
        if (!naddr) continue;
        const uint16_t *w = GUEST_PTR(const uint16_t, naddr);
        const char *p = name;
        while (1) {
            int c1 = (unsigned char)*p;
            int c2 = (int)(w[0] & 0xFFu);
            if (c1 >= 'A' && c1 <= 'Z') c1 += 32;
            if (c2 >= 'A' && c2 <= 'Z') c2 += 32;
            if (c1 != c2) break;
            if (c1 == 0) return mem_r32(bank->iSamples + (uint32_t)i * 4u);
            p++;
            w++;
        }
    }
    return 0;
}

static uint32_t samplebank_find_name16(uint32_t bank_addr, uint32_t name16_addr) {
    CSampleBank *bank = GUEST_PTR(CSampleBank, bank_addr);
    for (int32_t i = 0; i < bank->iCount; i++) {
        uint32_t naddr = mem_r32(bank->iNames + (uint32_t)i * 4u);
        if (!naddr) continue;
        const uint8_t *p1 = mem_ptr(name16_addr);
        const uint8_t *p2 = mem_ptr(naddr);
        int c1, c2;
        do {
            c1 = p1[0]; p1 += 2;
            if (c1 > 0x40 && c1 <= 0x5A) c1 += 0x20;
            c2 = p2[0]; p2 += 2;
            if (c2 > 0x40 && c2 <= 0x5A) c2 += 0x20;
        } while (c1 == c2 && c1 != 0);
        if (c1 == c2) return mem_r32(bank->iSamples + (uint32_t)i * 4u);
    }
    return 0;
}

static uint32_t samplebank_get_sample(uint32_t bank_addr, int32_t idx) {
    CSampleBank *bank = GUEST_PTR(CSampleBank, bank_addr);
    if (idx < 0 || idx > bank->iCount) return 0;
    return mem_r32(bank->iSamples + (uint32_t)idx * 4u);
}

static void samplebank_dtor(uint32_t bank_addr, uint32_t delete_flag) {
    CSampleBank *bank = GUEST_PTR(CSampleBank, bank_addr);
    bank->vtable = VTABLE_CSAMPLEBANK;
    if (bank->iSamples) {
        for (int32_t i = 0; i < bank->iCount; i++) {
            uint32_t s = mem_r32(bank->iSamples + (uint32_t)i * 4u);
            if (s) {
                csample_dtor(s, 3);
                mem_w32(bank->iSamples + (uint32_t)i * 4u, 0);
            }
        }
        guest_free(bank->iSamples);
        bank->iSamples = 0;
    }
    if (bank->iNames) {
        for (int32_t i = 0; i < bank->iCount; i++) {
            uint32_t n = mem_r32(bank->iNames + (uint32_t)i * 4u);
            if (n) {
                guest_free(n);
                mem_w32(bank->iNames + (uint32_t)i * 4u, 0);
            }
        }
        guest_free(bank->iNames);
        bank->iNames = 0;
    }
    bank->iCount = 0;
    if (delete_flag & 1u) guest_free(bank_addr);
}

static void samplebank_construct_l(Cpu *cpu, uint32_t bank_addr, uint32_t data_ptr, uint32_t data_len, uint32_t mixer_addr) {
    CSampleBank *bank = GUEST_PTR(CSampleBank, bank_addr);
    if (!data_ptr) return;
    const uint8_t *buf = mem_ptr(data_ptr);
    const uint8_t *end = buf + data_len;
    int32_t real_count = 0;

    for (int pass = 0; pass < 2; pass++) {
        int32_t idx = 0;
        const uint8_t *cur = buf;
        while (cur < end) {
            const uint8_t *line_start = cur;
            while (cur < end && *cur != '\n') cur++;
            const uint8_t *line_end = cur;
            cur++;
            while (line_end > line_start && *line_end <= 0x20) line_end--;
            while (line_start < line_end && line_start < end && *line_start <= 0x20) line_start++;
            if (line_start >= end || *line_start == ';' || *line_start <= 0x1F) continue;

            if (pass == 1) {
                uint32_t name_addr = guest_alloc_zero(0x80);
                mem_w32(bank->iNames + (uint32_t)idx * 4u, name_addr);
                uint16_t *w = GUEST_PTR(uint16_t, name_addr);
                char fname[64];
                int fi = 0;
                const uint8_t *p = line_start;
                while (p <= line_end && *p > 0x20 && fi < 62) {
                    w[fi] = (uint16_t)*p;
                    fname[fi] = (char)*p;
                    fi++;
                    p++;
                }
                w[fi] = 0;
                fname[fi] = '\0';
                uint32_t s_addr = audio_mixer_load_adpcm_l(cpu, mixer_addr, fname, -1);
                mem_w32(bank->iSamples + (uint32_t)idx * 4u, s_addr);
            }
            idx++;
        }
        if (pass == 0) {
            real_count = idx;
            bank->iCount   = real_count * 2;
            bank->iNames   = guest_alloc_zero((uint32_t)bank->iCount * 4u);
            bank->iSamples = guest_alloc_zero((uint32_t)bank->iCount * 4u);
        }
    }

    /* Second half: NULL(<name>) silence clones matching each real sample's duration */
    for (int32_t i = real_count; i < bank->iCount; i++) {
        uint32_t s_addr = guest_alloc_zero(sizeof(CSample));
        CSample *ns = GUEST_PTR(CSample, s_addr);
        CSample *orig = GUEST_PTR(CSample, mem_r32(bank->iSamples + (uint32_t)(i - real_count) * 4u));
        ns->vtable        = VTABLE_CSAMPLE;
        ns->iNameLenType  = (3u << 28) | 0u; /* TBuf16<0x80> */
        ns->iNameMaxLen   = 0x80;
        ns->iScaledPcmPtr = 0;
        ns->iAdpcmBytes   = orig->iAdpcmBytes;
        ns->iId           = -1;
        mem_w32(bank->iSamples + (uint32_t)i * 4u, s_addr);

        uint32_t name_addr = guest_alloc_zero(0x80);
        mem_w32(bank->iNames + (uint32_t)i * 4u, name_addr);
        /* Original IOMO quirk at 0x10092170: zeroed iNames[real_count] on every iteration
           (which clears iNames[real_count] once i > real_count). Preserve for 100% WAV parity! */
        uint32_t first_null_name = mem_r32(bank->iNames + (uint32_t)real_count * 4u);
        if (first_null_name) memset(mem_ptr(first_null_name), 0, 0x80);

        uint16_t *dst = GUEST_PTR(uint16_t, name_addr);
        int k = 0;
        const char *pfx = "NULL(";
        while (pfx[k]) { dst[k] = (uint16_t)pfx[k]; k++; }
        uint32_t orig_len = orig->iNameLenType & 0x0FFFFFFFu;
        for (uint32_t j = 0; j < orig_len && k < 61; j++) {
            dst[k++] = orig->iNameChars[j];
        }
        dst[k++] = (uint16_t)')';
        dst[k]   = 0;
    }
}

/* =========================================================================
 * 7. CGroove & Groove Script Parser (0x1008FBE4..0x10090010, 0x10090A80..0x10091D04)
 * ========================================================================= */
static uint32_t groove_create_channel(uint32_t groove_addr, uint32_t ch_idx, uint32_t num_groovelets) {
    CGroove *g = GUEST_PTR(CGroove, groove_addr);
    if (ch_idx >= g->iNumChannels) return 0;
    uint32_t old = mem_r32(g->iChannels + ch_idx * 4u);
    if (old) {
        groovech_dtor(old, 3);
        mem_w32(g->iChannels + ch_idx * 4u, 0);
    }
    uint32_t ch = groovech_new_l(num_groovelets, groove_addr + 0x14u);
    mem_w32(g->iChannels + ch_idx * 4u, ch);
    return ch;
}

static uint32_t groove_next_sample(uint32_t groove_addr, uint32_t ch_idx) {
    CGroove *g = GUEST_PTR(CGroove, groove_addr);
    if (ch_idx >= g->iNumChannels) return 0;
    uint32_t ch = mem_r32(g->iChannels + ch_idx * 4u);
    if (!ch) return 0;
    uint32_t master = (ch_idx == g->iMasterChIdx) ? 0u : mem_r32(g->iChannels + g->iMasterChIdx * 4u);
    return groovech_next_sample(ch, master);
}

static void groove_clear_master_ticked(uint32_t groove_addr) {
    CGroove *g = GUEST_PTR(CGroove, groove_addr);
    for (uint32_t i = 0; i < g->iNumChannels; i++) {
        uint32_t ch = mem_r32(g->iChannels + i * 4u);
        if (ch) GUEST_PTR(CGrooveChannel, ch)->iMasterTicked = 0;
    }
}

static uint32_t groove_is_master_ticked(uint32_t groove_addr) {
    CGroove *g = GUEST_PTR(CGroove, groove_addr);
    if (!g->iChannels) return 0;
    uint32_t ch = mem_r32(g->iChannels + g->iMasterChIdx * 4u);
    return ch ? GUEST_PTR(CGrooveChannel, ch)->iMasterTicked : 0;
}

static uint32_t groove_consume_pending(uint32_t groove_addr, uint32_t ch_idx) {
    CGroove *g = GUEST_PTR(CGroove, groove_addr);
    uint32_t ch = mem_r32(g->iChannels + ch_idx * 4u);
    if (!ch) return 0;
    CGrooveChannel *c = GUEST_PTR(CGrooveChannel, ch);
    uint32_t val = c->iPendingRefill;
    c->iPendingRefill = 0;
    return val;
}

static void groove_set_pending(uint32_t groove_addr, uint32_t ch_idx) {
    CGroove *g = GUEST_PTR(CGroove, groove_addr);
    uint32_t ch = mem_r32(g->iChannels + ch_idx * 4u);
    if (ch) GUEST_PTR(CGrooveChannel, ch)->iPendingRefill = 1;
}

static void groove_reset_all(uint32_t groove_addr) {
    CGroove *g = GUEST_PTR(CGroove, groove_addr);
    if (!g->iChannels) return;
    for (uint32_t i = 0; i < g->iNumChannels; i++) {
        uint32_t ch = mem_r32(g->iChannels + i * 4u);
        if (ch) groovech_reset(ch);
    }
}

static void groove_dtor(uint32_t groove_addr, uint32_t delete_flag) {
    CGroove *g = GUEST_PTR(CGroove, groove_addr);
    g->vtable = VTABLE_CGROOVE;
    for (uint32_t i = 0; i < g->iNumChannels; i++) {
        uint32_t ch = mem_r32(g->iChannels + i * 4u);
        if (ch) {
            groovech_dtor(ch, 3);
            mem_w32(g->iChannels + i * 4u, 0);
        }
    }
    if (g->iChannels) {
        guest_free(g->iChannels);
        g->iChannels = 0;
    }
    g->iNumChannels = 0;
    if (delete_flag & 1u) guest_free(groove_addr);
}

/* Clean host-side parser for Groove text scripts ([SAMPLE], [GROOVECHANNEL], [GROOVELET], [GROOVESTATE]) */
static void trim_span(const char *s, size_t *start, size_t *end) {
    while (*start < *end && (unsigned char)s[*start] <= 0x20) (*start)++;
    while (*end > *start && (unsigned char)s[*end - 1] <= 0x20) (*end)--;
}

static bool extract_next_tag(const char *text, size_t len, size_t *pos,
                             char *tag_out, size_t tag_cap,
                             const char **body_ptr, size_t *body_len) {
    const char *p = text + *pos;
    const char *end = text + len;
    const char *lb = memchr(p, '[', (size_t)(end - p));
    if (!lb) return false;
    const char *rb = memchr(lb + 1, ']', (size_t)(end - (lb + 1)));
    if (!rb) return false;

    size_t ts = (size_t)(lb + 1 - text), te = (size_t)(rb - text);
    trim_span(text, &ts, &te);
    size_t tlen = te - ts;
    if (tlen == 0 || tlen + 1 >= tag_cap) return false;
    memcpy(tag_out, text + ts, tlen);
    tag_out[tlen] = '\0';

    char close_tag[80];
    snprintf(close_tag, sizeof(close_tag), "[/%s]", tag_out);
    size_t close_len = strlen(close_tag);

    /* Find closing [/TAG] starting after ']' */
    const char *search = rb + 1;
    const char *found = NULL;
    while (search + close_len <= end) {
        if (memcmp(search, close_tag, close_len) == 0) {
            found = search;
            break;
        }
        search++;
    }
    if (!found) return false;

    size_t bs = (size_t)(rb + 1 - text);
    size_t be = (size_t)(found - text);
    trim_span(text, &bs, &be);
    *body_ptr = text + bs;
    *body_len = be - bs;
    *pos = (size_t)(found + close_len - text);
    return true;
}

typedef struct ParsedSampleRef {
    char alias[128];
    char bank_name[128];
} ParsedSampleRef;

static int32_t groove_parse_script(uint32_t groove_addr, uint32_t mixer_addr, uint32_t data_ptr, uint32_t data_len) {
    CAudioMixer *mixer = GUEST_PTR(CAudioMixer, mixer_addr);
    const char *text = (const char *)mem_ptr(data_ptr);
    size_t pos = 0;

    ParsedSampleRef samples[64];
    int num_samples = 0;

    /* 1. Extract all [SAMPLE] blocks while "[SAMPLE]" remains in input */
    while (pos < data_len) {
        /* Check if "[SAMPLE]" exists in remaining text */
        bool has_sample = false;
        for (size_t i = pos; i + 8 <= data_len; i++) {
            if (memcmp(text + i, "[SAMPLE]", 8) == 0) { has_sample = true; break; }
        }
        if (!has_sample) break;

        char tag[64];
        const char *body = NULL;
        size_t blen = 0;
        if (!extract_next_tag(text, data_len, &pos, tag, sizeof(tag), &body, &blen)) break;

        /* Split body at first ' ' into alias and bank_name */
        const char *sp = memchr(body, ' ', blen);
        if (sp && num_samples < 64) {
            size_t a0 = 0, a1 = (size_t)(sp - body);
            size_t b0 = a1 + 1, b1 = blen;
            trim_span(body, &a0, &a1);
            trim_span(body, &b0, &b1);
            size_t alen = a1 - a0; if (alen >= 127) alen = 127;
            size_t nlen = b1 - b0; if (nlen >= 127) nlen = 127;
            memcpy(samples[num_samples].alias, body + a0, alen);
            samples[num_samples].alias[alen] = '\0';
            memcpy(samples[num_samples].bank_name, body + b0, nlen);
            samples[num_samples].bank_name[nlen] = '\0';
            num_samples++;
        }
    }

    /* 2. Extract all [GROOVECHANNEL] blocks */
    uint32_t ch_idx = 0;
    while (pos < data_len) {
        char tag[64];
        const char *ch_body = NULL;
        size_t ch_len = 0;
        size_t saved_pos = pos;
        if (!extract_next_tag(text, data_len, &pos, tag, sizeof(tag), &ch_body, &ch_len)) break;
        if (strcmp(tag, "GROOVECHANNEL") != 0) {
            (void)saved_pos;
            break;
        }

        /* Temporary parsed groovelets & states for this channel */
        uint32_t gl_samples[64][128];
        uint8_t  gl_counts[64];
        uint32_t num_gl = 0;

        uint8_t  st_gl_idx[64];
        uint8_t  st_trans_count[64];
        uint8_t  st_trans_target[64][32];
        uint8_t  st_trans_pct[64][32];
        uint32_t num_st = 0;

        size_t cpos = 0;
        /* Parse all [GROOVELET] blocks */
        while (cpos < ch_len) {
            size_t peek = cpos;
            char subtag[64];
            const char *subbody = NULL;
            size_t sublen = 0;
            if (!extract_next_tag(ch_body, ch_len, &peek, subtag, sizeof(subtag), &subbody, &sublen)) break;
            if (strcmp(subtag, "GROOVELET") != 0) break;
            cpos = peek;

            uint8_t cnt = 0;
            size_t gp = 0;
            while (gp < sublen) {
                const char *comma = memchr(subbody + gp, ',', sublen - gp);
                if (!comma) break;
                size_t t0 = gp, t1 = (size_t)(comma - subbody);
                trim_span(subbody, &t0, &t1);
                char tok[128];
                size_t tl = t1 - t0; if (tl >= 127) tl = 127;
                memcpy(tok, subbody + t0, tl);
                tok[tl] = '\0';

                int found_idx = -1;
                for (int s = 0; s < num_samples; s++) {
                    if (strcmp(tok, samples[s].alias) == 0) { found_idx = s; break; }
                }
                if (found_idx >= 0) {
                    if (cnt < 128) gl_samples[num_gl][cnt++] = (uint32_t)found_idx;
                } else if (strcmp(tok, "NULL") == 0) {
                    if (cnt < 128) gl_samples[num_gl][cnt++] = 0xFFu;
                }
                gp = (size_t)(comma - subbody) + 1;
            }
            if (num_gl < 64) {
                gl_counts[num_gl] = cnt;
                num_gl++;
            }
        }

        /* Parse all [GROOVESTATE] blocks */
        while (cpos < ch_len) {
            size_t peek = cpos;
            char subtag[64];
            const char *subbody = NULL;
            size_t sublen = 0;
            if (!extract_next_tag(ch_body, ch_len, &peek, subtag, sizeof(subtag), &subbody, &sublen)) break;
            if (strcmp(subtag, "GROOVESTATE") != 0) break;
            cpos = peek;

            /* Copy subbody into null-terminated scratch */
            char sbuf[1024];
            size_t sl = sublen < sizeof(sbuf) - 1 ? sublen : sizeof(sbuf) - 1;
            memcpy(sbuf, subbody, sl);
            sbuf[sl] = '\0';

            const char *pg = strstr(sbuf, "PLAYS GROOVELET ");
            if (!pg) continue;
            pg += 16;
            while (*pg && (unsigned char)*pg <= 0x20) pg++;
            uint8_t gl_id = (uint8_t)strtol(pg, NULL, 10);
            st_gl_idx[num_st] = gl_id;

            uint8_t tcnt = 0;
            const char *ss = strstr(pg, "SELECTS STATE ");
            while (ss && tcnt < 32) {
                ss += 14;
                while (*ss && (unsigned char)*ss <= 0x20) ss++;
                char *after_st = NULL;
                uint8_t target = (uint8_t)strtol(ss, &after_st, 10);
                const char *pct_sign = strchr(after_st, '%');
                if (!pct_sign) break;
                const char *pnum = pct_sign;
                while (pnum > after_st && (unsigned char)pnum[-1] <= 0x20) pnum--;
                while (pnum > after_st && isdigit((unsigned char)pnum[-1])) pnum--;
                uint8_t pct = (uint8_t)strtol(pnum, NULL, 10);

                st_trans_target[num_st][tcnt] = target;
                st_trans_pct[num_st][tcnt]    = pct;
                tcnt++;
                ss = strstr(pct_sign + 1, "SELECTS STATE ");
            }
            st_trans_count[num_st] = tcnt;
            if (num_st < 64) num_st++;
        }

        /* Build runtime CGrooveChannel, CGroovelet, and CGrooveState objects */
        uint32_t chan_addr = groove_create_channel(groove_addr, ch_idx, num_gl);
        for (uint32_t g = 0; g < num_gl; g++) {
            uint32_t gl_addr = groovech_create_groovelet(chan_addr, g, gl_counts[g]);
            if (gl_counts[g] > 0 && gl_samples[g][0] == 0xFFu) {
                groovelet_fill_sample(gl_addr, 0);
            } else {
                for (uint32_t k = 0; k < gl_counts[g]; k++) {
                    uint32_t sidx = gl_samples[g][k];
                    uint32_t sptr = 0;
                    if (sidx != 0xFFu && (int)sidx < num_samples) {
                        sptr = samplebank_find_cstr(mixer->iSampleBank, samples[sidx].bank_name);
                    }
                    groovelet_set_sample(gl_addr, k, sptr);
                }
            }
        }

        uint32_t states_addr = groovech_alloc_states(chan_addr, num_st);
        for (uint32_t s = 0; s < num_st; s++) {
            uint32_t st_addr = states_addr + s * sizeof(CGrooveState);
            GUEST_PTR(CGrooveState, st_addr)->iGrooveletIdx = st_gl_idx[s];
            uint32_t slot = 0;
            for (uint32_t t = 0; t < st_trans_count[s]; t++) {
                int32_t pct = st_trans_pct[s][t];
                int32_t end_slot = (int32_t)slot + (pct / 5) - 1;
                if (end_slot < (int32_t)slot) end_slot = (int32_t)slot;
                groovestate_fill_range(st_addr, slot, (uint32_t)end_slot, st_trans_target[s][t]);
                slot = (uint32_t)end_slot + 1u;
            }
        }
        ch_idx++;
    }
    return 0;
}

static uint32_t groove_new_l(uint32_t num_ch, uint32_t data_ptr, uint32_t data_len, uint32_t mixer_addr) {
    uint32_t g_addr = guest_alloc_zero(sizeof(CGroove));
    CGroove *g = GUEST_PTR(CGroove, g_addr);
    g->vtable       = VTABLE_CGROOVE;
    g->iNumChannels = num_ch;
    g->iChannels    = guest_alloc_zero(num_ch * 4u);
    g->iMasterChIdx = 0;
    uint32_t t1 = sym_tick_count();
    uint32_t t2 = sym_tick_count();
    g->iRandSeedLo  = ~t2;
    g->iRandSeedHi  = t1;
    groove_parse_script(g_addr, mixer_addr, data_ptr, data_len);
    return g_addr;
}

/* =========================================================================
 * 8. 4-Channel PCM CAudioMixer (0x1008EEC4..0x1008F594, 0x10090014..0x10090A7C)
 * ========================================================================= */
static void mixer_alloc_buffers_l(uint32_t mixer_addr) {
    CAudioMixer *m = GUEST_PTR(CAudioMixer, mixer_addr);
    uint32_t even_sz = (uint32_t)(m->iBufBytes & ~1);
    m->iMixBuf = guest_alloc_zero(even_sz);
    /* Initialize TPtr8 at +0x124 pointing to iMixBuf */
    m->iOutDes[0] = (DES_PTR << 28) | ((uint32_t)m->iBufBytes & DES_LEN_MASK);
    m->iOutDes[1] = (uint32_t)m->iBufBytes;
    m->iOutDes[2] = m->iMixBuf;
    m->iTmpBuf174     = guest_alloc((uint32_t)m->iBufBytes);
    m->iChScratchPtrs = guest_alloc(16);
    m->iChMixPtrs     = guest_alloc(16);
    for (int ch = 0; ch < 4; ch++) {
        memset(&m->iChannels[ch], 0, sizeof(TMixerChannel));
        uint32_t buf = guest_alloc_zero(even_sz);
        mem_w32(m->iChScratchPtrs + (uint32_t)ch * 4u, buf);
        mem_w32(m->iChMixPtrs + (uint32_t)ch * 4u, buf);
    }
}

static void mixer_free_buffers(uint32_t mixer_addr) {
    CAudioMixer *m = GUEST_PTR(CAudioMixer, mixer_addr);
    if (m->iMixBuf)    { guest_free(m->iMixBuf);    m->iMixBuf = 0; }
    if (m->iTmpBuf174) { guest_free(m->iTmpBuf174); m->iTmpBuf174 = 0; }
    if (m->iChScratchPtrs) {
        for (int ch = 0; ch < 4; ch++) {
            uint32_t p = mem_r32(m->iChScratchPtrs + (uint32_t)ch * 4u);
            if (p) guest_free(p);
            mem_w32(m->iChScratchPtrs + (uint32_t)ch * 4u, 0);
        }
        guest_free(m->iChScratchPtrs);
        m->iChScratchPtrs = 0;
    }
    if (m->iChMixPtrs) {
        guest_free(m->iChMixPtrs);
        m->iChMixPtrs = 0;
    }
}

static void mixer_ctor(uint32_t mixer_addr, uint32_t pak_mgr, int32_t buf_bytes) {
    CAudioMixer *m = GUEST_PTR(CAudioMixer, mixer_addr);
    m->vtable       = VTABLE_CAUDIOMIXER;
    m->vtable_cb    = VTABLE_CAUDIOMIXER_CB;
    m->iPakMgr      = pak_mgr;
    m->iBufBytes    = buf_bytes;
    m->iField118    = 0;
    m->iField11C    = 0;
    m->iStreamState = 0;
    m->iOutDes[0]   = (DES_PTR << 28);
    m->iOutDes[1]   = 0;
    m->iOutDes[2]   = 0;
    /* TMdaAudioDataSettings package at +0x134 */
    uint32_t pkg = mixer_addr + 0x134u;
    mem_w32(pkg + 0x00, (DES_PTR << 28) | 0x2Cu);
    mem_w32(pkg + 0x04, 0x2Cu);
    mem_w32(pkg + 0x08, pkg);
    mem_w32(pkg + 0x0C, 0x10003949u);
    mem_w32(pkg + 0x10, 0x10003958u);
    memset(mem_ptr(mixer_addr + 0x150u), 0, 0x10);
    m->iSampleBank  = 0;
    m->iStopPending = 0;
}

static void mixer_construct_l(Cpu *cpu, uint32_t mixer_addr, int32_t buf_bytes) {
    CAudioMixer *m = GUEST_PTR(CAudioMixer, mixer_addr);
    m->iCoeEnv     = g_rt.coe_env_addr;
    m->iBufBytes   = buf_bytes;
    m->iHwVolume   = 0;
    m->iUserVolume = 0;
    /* CMdaAudioOutputStream::NewL(MMdaAudioOutputStreamCallback&, NULL) via IAT stub 0x10093A8C */
    m->iStream = guest_call(cpu, 0x10093A8Cu, mixer_addr + 4u, 0, 0, 0);
    /* iStream->Open(&m->iSettings) at vtable +16 */
    guest_vcall(cpu, m->iStream, 16, mixer_addr + 0x134u, 0, 0);
    m->iStreamState = 0;
    mixer_alloc_buffers_l(mixer_addr);
    m->iUnderflowed = 0;
}

uint32_t audio_mixer_new_l(Cpu *cpu, uint32_t pak_mgr_addr, int32_t buf_bytes) {
    uint32_t addr = guest_alloc_zero(sizeof(CAudioMixer));
    mixer_ctor(addr, pak_mgr_addr, buf_bytes);
    mixer_construct_l(cpu, addr, buf_bytes);
    return addr;
}

static void mixer_dtor(Cpu *cpu, uint32_t mixer_addr, uint32_t delete_flag) {
    CAudioMixer *m = GUEST_PTR(CAudioMixer, mixer_addr);
    m->vtable    = VTABLE_CAUDIOMIXER;
    m->vtable_cb = VTABLE_CAUDIOMIXER_CB;
    if (m->iStream) {
        guest_vcall(cpu, m->iStream, 8, 3, 0, 0);
    }
    if (m->iSampleBank) {
        samplebank_dtor(m->iSampleBank, 3);
        m->iSampleBank = 0;
    }
    mixer_free_buffers(mixer_addr);
    if (delete_flag & 1u) guest_free(mixer_addr);
}

static int16_t s_hq_last_sample[3] = { 0, 0, 0 };

static void extract_sample_name_ascii(const CSample *s, char *out, size_t cap) {
    if (!out || cap == 0) return;
    out[0] = '\0';
    if (!s) return;
    uint32_t len = s->iNameLenType & DES_LEN_MASK;
    if (len > 127u) len = 127u;
    if (len >= cap) len = (uint32_t)(cap - 1u);
    for (uint32_t i = 0; i < len; i++) {
        uint16_t ch = s->iNameChars[i];
        out[i] = (ch >= 0x20u && ch < 0x7Fu) ? (char)ch : '_';
    }
    out[len] = '\0';
}

void audio_mixer_set_volume(Cpu *cpu, uint32_t mixer_addr, int32_t vol) {
    CAudioMixer *m = GUEST_PTR(CAudioMixer, mixer_addr);
    m->iUserVolume = vol;
    audio_hq_set_master_vol_only(vol);
    if (m->iStreamState == 0) return;
    int32_t max_vol = (int32_t)guest_vcall(cpu, m->iStream, 20, 0, 0, 0);
    int32_t fx_max  = max_vol << 12;
    int32_t scale   = (int32_t)(((int64_t)fx_max * (int64_t)(0x40000000 / 0x8000)) >> 18);
    int32_t hw_vol  = (vol * scale) >> 12;
    if (hw_vol < 0)       hw_vol = 0;
    if (hw_vol > max_vol) hw_vol = max_vol;
    m->iHwVolume = hw_vol;
    guest_vcall(cpu, m->iStream, 28, (uint32_t)hw_vol, 0, 0);
}

void audio_mixer_stop(Cpu *cpu, uint32_t mixer_addr) {
    CAudioMixer *m = GUEST_PTR(CAudioMixer, mixer_addr);
    audio_hq_clear_groove_stems();
    s_hq_last_sample[0] = s_hq_last_sample[1] = s_hq_last_sample[2] = 0;
    m->iStopPending = 1;
    if (!m->iStream || m->iStreamState == 0) return;
    m->iStopPending = 0;
    if (m->iStreamState == 3) return;
    guest_vcall(cpu, m->iStream, 40, 0, 0, 0); /* iStream->Stop() */
    m->iStreamState = 3;
}

void audio_mixer_resume(Cpu *cpu, uint32_t mixer_addr) {
    CAudioMixer *m = GUEST_PTR(CAudioMixer, mixer_addr);
    if (!m->iStream || m->iStreamState == 0 || m->iStreamState == 2) return;
    m->iStopPending = 0;
    audio_mixer_mix_next_buffer(mixer_addr);
    guest_vcall(cpu, m->iStream, 36, mixer_addr + 0x124u, 0, 0); /* iStream->WriteL() */
    m->iStreamState = 2;
}

static void mixer_start_channel(CAudioMixer *m, TMixerChannel *ch, uint32_t sample_addr, uint8_t loops) {
    if (!sample_addr) {
        ch->iActive = 0;
        return;
    }
    CSample *s = GUEST_PTR(CSample, sample_addr);
    ch->iUnused0C   = 0;
    ch->iChunkWords = m->iBufBytes >> 2;
    ch->iActive     = 1;
    ch->iLoopsLeft  = (uint8_t)(loops - 1u);
    ch->iLoopCount  = loops;
    ch->iPosBytes   = 0;
    ch->iSample     = sample_addr;
    ch->iTotalBytes = s->iAdpcmBytes << 2;
    ch->iPad16      = 0;
    ch->iPad14      = 0;
}

static int32_t mixer_copy_chunk(uint32_t dst_addr, TMixerChannel *ch) {
    CSample *s = GUEST_PTR(CSample, ch->iSample);
    uint32_t rem = (uint32_t)(s->iAdpcmBytes - (ch->iPosBytes >> 2));
    uint32_t req = (uint32_t)ch->iChunkWords;
    uint32_t words = (rem < req) ? rem : req;
    if (words > req || words == 0) return 0;
    if (s->iScaledPcmPtr != 0) {
        memcpy(mem_ptr(dst_addr), mem_ptr(s->iScaledPcmPtr + (uint32_t)ch->iPosBytes), words << 2);
    }
    return (int32_t)(words << 2);
}

void audio_mixer_set_groove(uint32_t mixer_addr, uint32_t groove_addr) {
    CAudioMixer *m = GUEST_PTR(CAudioMixer, mixer_addr);
    if (m->iActiveGroove == groove_addr) return;
    if (m->iActiveGroove != 0) audio_mixer_stop_groove(mixer_addr);
    m->iActiveGroove = groove_addr;
    groove_reset_all(groove_addr);
    for (int ch = 0; ch < 4; ch++) {
        m->iChannels[ch].iIsGroove  = 0;
        m->iChannels[ch].iPreempted = 0;
        memset(&m->iBackupCh[ch], 0, sizeof(TMixerChannel));
    }
    uint32_t nch = GUEST_PTR(CGroove, groove_addr)->iNumChannels;
    for (uint32_t ch = 0; ch < nch; ch++) {
        m->iChannels[ch].iIsGroove = 1;
        uint32_t scratch = mem_r32(m->iChScratchPtrs + ch * 4u);
        memset(mem_ptr(scratch), 0, (size_t)m->iBufBytes);
        mem_w32(m->iChMixPtrs + ch * 4u, scratch);
        uint32_t s = groove_next_sample(groove_addr, ch);
        mixer_start_channel(m, &m->iChannels[ch], s, 1);
    }
}

void audio_mixer_play_sample(uint32_t mixer_addr, uint32_t sample_addr, uint8_t loops) {
    if (g_cfg.hq_audio) {
        /* Dedicated 12-voice polyphonic SFX bank: never preempts the 3 Groove music stems */
        int32_t sfx_id = sample_addr ? GUEST_PTR(CSample, sample_addr)->iId : -1;
        audio_hq_play_sfx(sample_addr, sfx_id, loops);
        return;
    }

    CAudioMixer *m = GUEST_PTR(CAudioMixer, mixer_addr);
    /* Pass 1: find completely free non-Groove channel */
    for (int ch = 0; ch < 4; ch++) {
        if (!m->iChannels[ch].iActive && !m->iChannels[ch].iIsGroove) {
            mixer_start_channel(m, &m->iChannels[ch], sample_addr, loops);
            return;
        }
    }
    /* Pass 2: preempt an inactive or silent Groove channel (channels 1..3, never master ch 0) */
    for (int ch = 1; ch < 4; ch++) {
        if (m->iChannels[ch].iIsGroove &&
            (!m->iChannels[ch].iActive || GUEST_PTR(CSample, m->iChannels[ch].iSample)->iScaledPcmPtr == 0)) {
            m->iBackupCh[ch] = m->iChannels[ch];
            mixer_start_channel(m, &m->iChannels[ch], sample_addr, loops);
            m->iChannels[ch].iIsGroove  = 0;
            m->iChannels[ch].iPreempted = 1;
            return;
        }
    }
    /* Pass 3: force onto channel 2 */
    mixer_start_channel(m, &m->iChannels[2], sample_addr, loops);
    if (m->iChannels[2].iIsGroove) m->iChannels[2].iPreempted = 1;
    m->iChannels[2].iIsGroove = 0;
}

static void mixer_stop_channel(uint32_t mixer_addr, uint32_t ch) {
    if (ch > 3u) return;
    CAudioMixer *m = GUEST_PTR(CAudioMixer, mixer_addr);
    if (m->iChannels[ch].iIsGroove) return;
    m->iChannels[ch].iActive = 0;
    if (m->iChannels[ch].iPreempted) {
        m->iChannels[ch].iIsGroove  = 1;
        m->iChannels[ch].iPreempted = 0;
    }
}

void audio_mixer_stop_sample_id(uint32_t mixer_addr, int32_t id) {
    audio_hq_stop_sfx_id(id);
    CAudioMixer *m = GUEST_PTR(CAudioMixer, mixer_addr);
    for (uint32_t ch = 0; ch < 4u; ch++) {
        uint32_t s_addr = m->iChannels[ch].iSample;
        if (s_addr && !m->iChannels[ch].iIsGroove && m->iChannels[ch].iActive &&
            GUEST_PTR(CSample, s_addr)->iId == id) {
            mixer_stop_channel(mixer_addr, ch);
            return;
        }
    }
}

int32_t audio_mixer_is_sample_playing(uint32_t mixer_addr, int32_t id) {
    if (g_cfg.hq_audio && audio_hq_is_sfx_playing(id)) {
        return 1;
    }
    CAudioMixer *m = GUEST_PTR(CAudioMixer, mixer_addr);
    for (uint32_t ch = 0; ch < 4u; ch++) {
        uint32_t s_addr = m->iChannels[ch].iSample;
        if (s_addr && !m->iChannels[ch].iIsGroove && m->iChannels[ch].iActive &&
            GUEST_PTR(CSample, s_addr)->iId == id) {
            return 1;
        }
    }
    return 0;
}

void audio_mixer_stop_all_sfx(uint32_t mixer_addr) {
    audio_hq_stop_all_sfx();
    for (uint32_t ch = 0; ch < 4u; ch++) {
        mixer_stop_channel(mixer_addr, ch);
    }
}

void audio_mixer_stop_groove(uint32_t mixer_addr) {
    audio_hq_clear_groove_stems();
    s_hq_last_sample[0] = s_hq_last_sample[1] = s_hq_last_sample[2] = 0;
    CAudioMixer *m = GUEST_PTR(CAudioMixer, mixer_addr);
    for (int ch = 0; ch < 4; ch++) {
        if (m->iChannels[ch].iIsGroove || m->iChannels[ch].iPreempted) {
            m->iChannels[ch].iActive    = 0;
            m->iChannels[ch].iIsGroove  = 0;
            m->iChannels[ch].iPreempted = 0;
        }
    }
    m->iActiveGroove = 0;
}

void audio_mixer_mix_next_buffer(uint32_t mixer_addr) {
    CAudioMixer *m = GUEST_PTR(CAudioMixer, mixer_addr);
    uint32_t master_sync = 0;
    int32_t num_samples = m->iBufBytes >> 1;

    static int16_t s_hq_stem_buf[3][1024];
    char           hq_name_buf[3][64];
    const int16_t *hq_stem_ptrs[3] = { NULL, NULL, NULL };
    const char    *hq_stem_name[3] = { NULL, NULL, NULL };
    int16_t        hq_prev_tail[3] = { 0, 0, 0 };
    int            hq_seam_pos[3]  = { -1, -1, -1 };
    bool           capture_hq      = g_cfg.hq_audio && (num_samples > 0 && num_samples <= 1024);

    for (uint32_t ch = 0; ch < 4u; ch++) {
        TMixerChannel *chan = &m->iChannels[ch];
        TMixerChannel *bak  = &m->iBackupCh[ch];
        bool switched_at_zero = false;

        if (chan->iIsGroove && groove_consume_pending(m->iActiveGroove, ch)) {
            uint32_t s = groove_next_sample(m->iActiveGroove, ch);
            if (s) {
                mixer_start_channel(m, chan, s, 1);
                switched_at_zero = true;
            } else {
                groove_set_pending(m->iActiveGroove, ch);
            }
        }

        if (!chan->iActive) {
            uint32_t scratch = mem_r32(m->iChScratchPtrs + ch * 4u);
            mem_w32(m->iChMixPtrs + ch * 4u, scratch);
            memset(mem_ptr(scratch), 0, (size_t)m->iBufBytes);
            if (ch < 3u) s_hq_last_sample[ch] = 0;
            continue;
        }

        CSample *sample = GUEST_PTR(CSample, chan->iSample);
        int32_t adpcm_bytes = sample->iAdpcmBytes;
        int32_t rem_words   = adpcm_bytes - (chan->iPosBytes >> 2);
        int32_t orig_pos    = chan->iPosBytes;
        int32_t copied;

        if (rem_words < chan->iChunkWords) {
            uint32_t scratch = mem_r32(m->iChScratchPtrs + ch * 4u);
            copied = mixer_copy_chunk(scratch, chan);
            if (sample->iScaledPcmPtr != 0) {
                mem_w32(m->iChMixPtrs + ch * 4u, scratch);
            } else {
                mem_w32(m->iChMixPtrs + ch * 4u, scratch);
                memset(mem_ptr(scratch), 0, (size_t)m->iBufBytes);
            }
        } else {
            copied = chan->iChunkWords << 2;
            if (sample->iScaledPcmPtr != 0) {
                mem_w32(m->iChMixPtrs + ch * 4u, sample->iScaledPcmPtr + (uint32_t)chan->iPosBytes);
            } else {
                uint32_t scratch = mem_r32(m->iChScratchPtrs + ch * 4u);
                mem_w32(m->iChMixPtrs + ch * 4u, scratch);
                memset(mem_ptr(scratch), 0, (size_t)m->iBufBytes);
            }
        }

        bool is_hq_stem = capture_hq && ch < 3u && chan->iIsGroove;
        if (is_hq_stem) {
            extract_sample_name_ascii(sample, hq_name_buf[ch], sizeof(hq_name_buf[ch]));
            if (sample->iOrigPcmPtr != 0 && copied > 0) {
                memcpy(s_hq_stem_buf[ch], mem_ptr(sample->iOrigPcmPtr + (uint32_t)orig_pos), (size_t)copied);
            } else {
                memset(s_hq_stem_buf[ch], 0, (size_t)m->iBufBytes);
            }
            if (switched_at_zero) {
                hq_seam_pos[ch]  = 0;
                hq_prev_tail[ch] = s_hq_last_sample[ch];
            }
        }

        chan->iPosBytes += copied;
        if (chan->iPreempted) {
            bak->iPosBytes += (chan->iChunkWords << 2);
        }

        if (master_sync && chan->iIsGroove) {
            if ((adpcm_bytes << 2) - chan->iPosBytes < m->iBufBytes) {
                copied = 0;
            }
        }

        if (copied < m->iBufBytes) {
            uint32_t tail_ptr   = mem_r32(m->iChMixPtrs + ch * 4u) + (uint32_t)(copied & ~1);
            int32_t  tail_bytes = m->iBufBytes - copied;
            int      stop_ch    = 0;

            if (chan->iIsGroove) {
                uint32_t s = groove_next_sample(m->iActiveGroove, ch);
                if (s) {
                    mixer_start_channel(m, chan, s, 1);
                } else {
                    if (ch == 0u) master_sync = 1;
                    stop_ch = 1;
                    groove_set_pending(m->iActiveGroove, ch);
                }
            } else {
                if ((chan->iLoopCount == 0 || chan->iLoopsLeft == 0) && chan->iLoopCount != 0xFFu) {
                    stop_ch = 1;
                }
            }

            if (stop_ch) {
                memset(mem_ptr(tail_ptr), 0, (size_t)tail_bytes);
                chan->iActive = 0;
                if (chan->iPreempted) {
                    *chan = *bak;
                    chan->iPreempted = 0;
                    chan->iIsGroove  = 1;
                    if (!chan->iSample || GUEST_PTR(CSample, chan->iSample)->iAdpcmBytes <= (chan->iPosBytes >> 2)) {
                        groove_set_pending(m->iActiveGroove, ch);
                        chan->iActive = 0;
                    } else {
                        chan->iActive = 1;
                    }
                }
            } else {
                chan->iPosBytes   = 0;
                chan->iChunkWords = (int32_t)((uint32_t)tail_bytes >> 2);
                mixer_copy_chunk(tail_ptr, chan);
                chan->iChunkWords = m->iBufBytes >> 2;
                chan->iLoopsLeft--;
                chan->iPosBytes   = tail_bytes;
            }

            if (is_hq_stem) {
                int head_samples = copied >> 1;
                hq_seam_pos[ch]  = head_samples;
                hq_prev_tail[ch] = (head_samples > 0) ? s_hq_stem_buf[ch][head_samples - 1]
                                                      : s_hq_last_sample[ch];
                if (stop_ch) {
                    memset(s_hq_stem_buf[ch] + head_samples, 0, (size_t)tail_bytes);
                } else {
                    CSample *next_s = chan->iSample ? GUEST_PTR(CSample, chan->iSample) : NULL;
                    if (next_s && next_s->iOrigPcmPtr != 0) {
                        int32_t avail_bytes = next_s->iAdpcmBytes * 4;
                        int32_t copy_b = (tail_bytes < avail_bytes) ? tail_bytes : avail_bytes;
                        if (copy_b > 0) {
                            memcpy(s_hq_stem_buf[ch] + head_samples, mem_ptr(next_s->iOrigPcmPtr), (size_t)copy_b);
                        }
                        if (copy_b < tail_bytes) {
                            memset((uint8_t *)(s_hq_stem_buf[ch] + head_samples) + copy_b, 0,
                                   (size_t)(tail_bytes - copy_b));
                        }
                        if (head_samples < (num_samples / 2)) {
                            extract_sample_name_ascii(next_s, hq_name_buf[ch], sizeof(hq_name_buf[ch]));
                        }
                    } else {
                        memset(s_hq_stem_buf[ch] + head_samples, 0, (size_t)tail_bytes);
                    }
                }
            }
        }

        if (is_hq_stem) {
            hq_stem_ptrs[ch]    = s_hq_stem_buf[ch];
            hq_stem_name[ch]    = hq_name_buf[ch];
            s_hq_last_sample[ch]= s_hq_stem_buf[ch][num_samples - 1];
        }

        if (ch == 0u && chan->iIsGroove) {
            master_sync = groove_is_master_ticked(m->iActiveGroove) & 0xFFu;
        }
    }

    /* 4-channel 16-bit PCM sum + >> 1 + clamp (preserved intact for --raw-audio / live F7 toggle) */
    int16_t *out = GUEST_PTR(int16_t, m->iMixBuf);
    const int16_t *p0 = GUEST_PTR(const int16_t, mem_r32(m->iChMixPtrs + 0u));
    const int16_t *p1 = GUEST_PTR(const int16_t, mem_r32(m->iChMixPtrs + 4u));
    const int16_t *p2 = GUEST_PTR(const int16_t, mem_r32(m->iChMixPtrs + 8u));
    const int16_t *p3 = GUEST_PTR(const int16_t, mem_r32(m->iChMixPtrs + 12u));
    for (int32_t i = 0; i < num_samples; i++) {
        int32_t sum = ((int32_t)p0[i] + (int32_t)p1[i] + (int32_t)p2[i] + (int32_t)p3[i]) >> 1;
        if (sum >= 0x8000)  sum = 0x7FFF;
        if (sum < -0x8000)  sum = -0x8000;
        out[i] = (int16_t)sum;
    }

    if (capture_hq) {
        int in_rate = (g_rt.audio.sample_rate > 0) ? g_rt.audio.sample_rate : 8000;
        audio_hq_mix_multistem_frame(hq_stem_ptrs, hq_prev_tail, hq_stem_name,
                                     hq_seam_pos, num_samples, in_rate);
    }

    if (m->iActiveGroove) {
        groove_clear_master_ticked(m->iActiveGroove);
    }
}

uint32_t audio_mixer_load_adpcm_l(Cpu *cpu, uint32_t mixer_addr, const char *filename, int32_t id) {
    CAudioMixer *m = GUEST_PTR(CAudioMixer, mixer_addr);
    uint32_t s_addr = guest_alloc_zero(sizeof(CSample));
    CSample *s = GUEST_PTR(CSample, s_addr);
    s->vtable       = VTABLE_CSAMPLE;
    s->iId          = id;
    s->iNameMaxLen  = 0x80;
    size_t flen = strlen(filename);
    if (flen > 0x7F) flen = 0x7F;
    s->iNameLenType = (3u << 28) | (uint32_t)flen;
    for (size_t i = 0; i < flen; i++) s->iNameChars[i] = (uint16_t)(unsigned char)filename[i];
    s->iNameChars[flen] = 0;

    uint32_t data_addr = 0, data_size = 0;
    if (!pak_find_entry(m->iPakMgr, filename, &data_addr, &data_size) || data_addr == 0) {
        hle_leave(cpu, -1);
        return 0;
    }
    s->iAdpcmBytes   = (int32_t)data_size;
    s->iScaledPcmPtr = guest_alloc(data_size * 4u);
    TAdpcmState st = { 0, 0, 0 };
    adpcm_decode(mem_ptr(data_addr), GUEST_PTR(int16_t, s->iScaledPcmPtr), (int32_t)(data_size * 2u), &st, 1);
    s->iOrigPcmPtr   = guest_alloc(data_size * 4u);
    memcpy(mem_ptr(s->iOrigPcmPtr), mem_ptr(s->iScaledPcmPtr), data_size * 4u);
    return s_addr;
}

/* =========================================================================
 * 9. CgameEngine Audio Manager Methods (0x1000AAA4..0x1000B79F)
 * ========================================================================= */
static const struct { int id; const char *file; } kSfxTable[21] = {
    { 12, "Boost2_2.adp" },
    {  7, "Boost_Expired2_2.adp" },
    {  9, "Break_Wall3_2.adp" },
    {  1, "Die2_1.adp" },
    { 14, "Hyperspace2_2.adp" },
    {  2, "Invincible1_2.adp" },
    { 10, "Page_Change2_1.adp" },
    {  0, "Pickup1_2.adp" },
    {  6, "PPath_Collect3_1.adp" },
    {  5, "PPath_Comp1_3.adp" },
    { 15, "Score1_2.adp" },
    { 13, "Select2_1.adp" },
    { 11, "Solid_Wall4_2.adp" },
    {  3, "Take_Lead1_1.adp" },
    {  4, "Time_Low1_2.adp" },
    {  8, "Tunnel2_2.adp" },
    { 16, "Continue_Count1_1.adp" },
    { 17, "Extra_Life1_1.adp" },
    { 18, "Word_Complete1_1.adp" },
    { 19, "Level_Complete2_1.adp" },
    { 20, "Spawn2_1.adp" },
};

static void scale_sample_pcm(uint32_t sample_addr, int32_t vol) {
    CSample *s = GUEST_PTR(CSample, sample_addr);
    if (s->iOrigPcmPtr && s->iScaledPcmPtr) {
        const int16_t *src = GUEST_PTR(const int16_t, s->iOrigPcmPtr);
        int16_t *dst       = GUEST_PTR(int16_t, s->iScaledPcmPtr);
        int32_t n = s->iAdpcmBytes * 2;
        for (int32_t i = 0; i < n; i++) {
            dst[i] = (int16_t)(((int32_t)vol * (int32_t)src[i]) / 8);
        }
    }
    s->iVolApplied = 1;
}

static void eng_apply_audio_volumes(Cpu *cpu, uint32_t eng_addr) {
    uint32_t mixer_addr = mem_r32(eng_addr + 0x298u);
    if (!mixer_addr) return;
    int32_t sfx_vol = (int32_t)mem_r32(eng_addr + 0x78u);
    for (int i = 0; i < 21; i++) {
        uint32_t s = mem_r32(eng_addr + 0x29Cu + (uint32_t)i * 4u);
        scale_sample_pcm(s, sfx_vol);
    }
    uint32_t bank_addr = GUEST_PTR(CAudioMixer, mixer_addr)->iSampleBank;
    int32_t bank_cnt   = GUEST_PTR(CSampleBank, bank_addr)->iCount;
    int32_t mus_vol    = (int32_t)mem_r32(eng_addr + 0x74u);
    for (int32_t i = 0; i < bank_cnt; i++) {
        uint32_t s = samplebank_get_sample(bank_addr, i);
        scale_sample_pcm(s, mus_vol);
    }

    int32_t master_vol = (int32_t)mem_r32(eng_addr + 0x70u);
    uint8_t sfx_en     = mem_r8(eng_addr + 0x7Cu);
    uint8_t mus_en     = mem_r8(eng_addr + 0x7Du);
    audio_hq_set_game_volumes(mus_en ? mus_vol : 0, sfx_en ? sfx_vol : 0, master_vol);

    /* Skip stream state changes if phone/background lock is active */
    uint32_t appui_ptr = mem_r32(eng_addr + 0x18AA0u);
    if (appui_ptr) {
        uint32_t sub = mem_r32(appui_ptr + 0x30u);
        if (mem_r32(sub + 0x38u) != 0) return;
    }

    CAudioMixer *m = GUEST_PTR(CAudioMixer, mixer_addr);

    if (m->iStreamState == 2) {
        if ((!sfx_en && !mus_en) || master_vol == 1) {
            if (master_vol == 1) {
                mem_w8(eng_addr + 0x7Cu, 0);
                mem_w8(eng_addr + 0x7Du, 0);
                audio_hq_set_game_volumes(0, 0, master_vol);
            }
            audio_mixer_stop(cpu, mixer_addr);
        }
    } else {
        if ((sfx_en || mus_en) && master_vol > 1) {
            uint8_t new_sfx = (sfx_vol > 1) ? 1 : 0;
            uint8_t new_mus = (mus_vol > 1) ? 1 : 0;
            mem_w8(eng_addr + 0x7Cu, new_sfx);
            mem_w8(eng_addr + 0x7Du, new_mus);
            audio_hq_set_game_volumes(new_mus ? mus_vol : 0, new_sfx ? sfx_vol : 0, master_vol);
            audio_mixer_resume(cpu, mixer_addr);
            audio_mixer_set_volume(cpu, mixer_addr, master_vol);
        }
    }
}

static void eng_load_groove_master_l(uint32_t eng_addr, uint32_t data_ptr, uint32_t data_len) {
    mem_w32(eng_addr + 0x300u, 0);
    if (!data_ptr) return;
    const uint8_t *buf = mem_ptr(data_ptr);
    const uint8_t *end = buf + data_len;
    uint32_t mixer_addr = mem_r32(eng_addr + 0x298u);

    for (int pass = 0; pass < 2; pass++) {
        int32_t idx = 0;
        const uint8_t *cur = buf;
        while (cur < end) {
            const uint8_t *ls = cur;
            while (cur < end && *cur != '\n') cur++;
            const uint8_t *le = cur;
            cur++;
            while (le > ls && *le <= 0x20) le--;
            while (ls < le && ls < end && *ls <= 0x20) ls++;
            if (ls >= end || *ls == ';' || *ls <= 0x1F) continue;

            if (pass == 1) {
                const uint8_t *p = ls;
                while (*p == ' ' || *p == '\t') p++;
                int neg = 0;
                if (*p == '-') { neg = 1; p++; }
                else if (*p == '+') { p++; }
                int32_t val = 0;
                while (*p >= '0' && *p <= '9') {
                    val = val * 10 + (*p - '0');
                    p++;
                }
                if (neg) val = -val;
                mem_w32(mem_r32(eng_addr + 0x2FCu) + (uint32_t)idx * 4u, (uint32_t)val);

                while (ls < le && ls < end) {
                    if (*ls++ == ':') break;
                }
                char fname[128];
                int fi = 0;
                while (ls <= le && *ls > 0x20 && fi < 126) {
                    fname[fi++] = (char)*ls++;
                }
                fname[fi] = '\0';

                uint32_t fptr = 0, flen = 0;
                pak_find_entry(eng_addr, fname, &fptr, &flen);
                uint32_t g_addr = groove_new_l(3, fptr, flen, mixer_addr);
                mem_w32(mem_r32(eng_addr + 0x2F0u) + (uint32_t)idx * 4u, g_addr);
            }
            idx++;
        }
        if (pass == 0) {
            uint32_t grooves = guest_alloc_zero((uint32_t)idx * 4u);
            uint32_t thresh  = guest_alloc_zero((uint32_t)idx * 4u);
            mem_w32(eng_addr + 0x2F0u, grooves);
            mem_w32(eng_addr + 0x2FCu, thresh);
            mem_w32(eng_addr + 0x300u, (uint32_t)idx);
        }
    }
}

/* =========================================================================
 * 10. ARM ABI Bridge Wrappers (dropped cleanly in standalone native build)
 * ========================================================================= */
bool decomp_adpcm_decode(Cpu *cpu) {
    adpcm_decode(mem_ptr(cpu->r[0]), GUEST_PTR(int16_t, cpu->r[1]),
                 (int32_t)cpu->r[2], GUEST_PTR(TAdpcmState, cpu->r[3]),
                 mem_r8(cpu->r[13]));
    return true;
}

bool decomp_adpcm_decode_inner(Cpu *cpu) {
    adpcm_decode(mem_ptr(cpu->r[0]), GUEST_PTR(int16_t, cpu->r[1]),
                 (int32_t)cpu->r[2], GUEST_PTR(TAdpcmState, cpu->r[3]),
                 (uint8_t)cpu->r[14]);
    return true;
}

bool decomp_mixer_ctor(Cpu *cpu) {
    mixer_ctor(cpu->r[0], cpu->r[1], (int32_t)cpu->r[2]);
    return true;
}

bool decomp_mixer_dtor(Cpu *cpu) {
    mixer_dtor(cpu, cpu->r[0], cpu->r[1]);
    return true;
}

bool decomp_mixer_new_l(Cpu *cpu) {
    cpu->r[0] = audio_mixer_new_l(cpu, cpu->r[0], (int32_t)cpu->r[1]);
    return true;
}

bool decomp_mixer_construct_l(Cpu *cpu) {
    mixer_construct_l(cpu, cpu->r[0], (int32_t)cpu->r[1]);
    return true;
}

bool decomp_mixer_maosc_open_complete(Cpu *cpu) {
    uint32_t mixer_addr = cpu->r[0];
    int32_t err = (int32_t)cpu->r[1];
    if (err != 0) return true;
    CAudioMixer *m = GUEST_PTR(CAudioMixer, mixer_addr);
    guest_vcall(cpu, m->iStream, 12, 0x10u, 0x2000000u, 0);        /* SetAudioPropertiesL(8kHz, mono) */
    guest_vcall(cpu, m->iStream, 32, (uint32_t)-100, 0, 0);        /* SetPriority(-100, 0) */
    m->iStreamState = 1;
    audio_mixer_set_volume(cpu, mixer_addr, m->iUserVolume);
    if (m->iStopPending) {
        audio_mixer_stop(cpu, mixer_addr);
    } else {
        guest_vcall(cpu, m->iStream, 36, mixer_addr + 0x124u, 0, 0); /* WriteL */
        m->iStreamState = 2;
    }
    return true;
}

bool decomp_mixer_set_volume(Cpu *cpu) {
    audio_mixer_set_volume(cpu, cpu->r[0], (int32_t)cpu->r[1]);
    return true;
}

bool decomp_mixer_maosc_buf_copied(Cpu *cpu) {
    uint32_t mixer_addr = cpu->r[0];
    int32_t  err        = (int32_t)cpu->r[1];
    uint32_t buf_des    = cpu->r[2];
    CAudioMixer *m = GUEST_PTR(CAudioMixer, mixer_addr);
    if (err == 0) {
        if (m->iStopPending) {
            audio_mixer_stop(cpu, mixer_addr);
        } else {
            audio_mixer_mix_next_buffer(mixer_addr);
            guest_vcall(cpu, m->iStream, 36, buf_des, 0, 0);
        }
    } else if (err == -10 || err == -13 || err == -14) {
        m->iUnderflowed = 1;
    }
    return true;
}

bool decomp_mixer_stop(Cpu *cpu) {
    audio_mixer_stop(cpu, cpu->r[0]);
    return true;
}

bool decomp_mixer_resume(Cpu *cpu) {
    audio_mixer_resume(cpu, cpu->r[0]);
    return true;
}

bool decomp_mixer_recover_underflow(Cpu *cpu) {
    CAudioMixer *m = GUEST_PTR(CAudioMixer, cpu->r[0]);
    if (m->iStreamState != 3 && m->iUnderflowed != 0) {
        audio_mixer_resume(cpu, cpu->r[0]);
    }
    return true;
}

bool decomp_mixer_set_groove(Cpu *cpu) {
    audio_mixer_set_groove(cpu->r[0], cpu->r[1]);
    return true;
}

bool decomp_groovelet_new_lc(Cpu *cpu) {
    uint32_t g = groovelet_new_l(cpu->r[0]);
    if (cpu->cleanup_depth < MAX_CLEANUP_ITEMS) {
        cpu->cleanup[cpu->cleanup_depth++] = (CleanupItem){ g, 0 };
    }
    cpu->r[0] = g;
    return true;
}

bool decomp_groovelet_new_l(Cpu *cpu) {
    cpu->r[0] = groovelet_new_l(cpu->r[0]);
    return true;
}

bool decomp_groovelet_ctor(Cpu *cpu) {
    CGroovelet *g = GUEST_PTR(CGroovelet, cpu->r[0]);
    g->vtable   = VTABLE_CGROOVELET;
    g->iSamples = 0;
    g->iCount   = 0;
    g->iCursor  = 0;
    return true;
}

bool decomp_groovelet_construct_l(Cpu *cpu) {
    CGroovelet *g = GUEST_PTR(CGroovelet, cpu->r[0]);
    g->iCount   = cpu->r[1];
    g->iCursor  = 0;
    g->iSamples = guest_alloc(cpu->r[1] * 4u);
    return true;
}

bool decomp_groovelet_dtor(Cpu *cpu) {
    groovelet_dtor(cpu->r[0], cpu->r[1]);
    return true;
}

bool decomp_groovelet_next_sample(Cpu *cpu) {
    cpu->r[0] = groovelet_next_sample(cpu->r[0]);
    return true;
}

bool decomp_groovelet_set_sample(Cpu *cpu) {
    groovelet_set_sample(cpu->r[0], cpu->r[1], cpu->r[2]);
    return true;
}

bool decomp_groovelet_fill_sample(Cpu *cpu) {
    groovelet_fill_sample(cpu->r[0], cpu->r[1]);
    return true;
}

bool decomp_groovestate_ctor(Cpu *cpu) {
    groovestate_ctor(cpu->r[0]);
    return true;
}

bool decomp_groovestate_dtor(Cpu *cpu) {
    GUEST_PTR(CGrooveState, cpu->r[0])->vtable = VTABLE_CGROOVESTATE;
    if (cpu->r[1] & 1u) guest_free(cpu->r[0]);
    return true;
}

bool decomp_groovestate_set_groovelet(Cpu *cpu) {
    GUEST_PTR(CGrooveState, cpu->r[0])->iGrooveletIdx = cpu->r[1];
    return true;
}

bool decomp_groovestate_fill_range(Cpu *cpu) {
    groovestate_fill_range(cpu->r[0], cpu->r[1], cpu->r[2], (uint8_t)cpu->r[3]);
    return true;
}

bool decomp_groovech_new_lc(Cpu *cpu) {
    uint32_t ch = groovech_new_l(cpu->r[0], cpu->r[1]);
    if (cpu->cleanup_depth < MAX_CLEANUP_ITEMS) {
        cpu->cleanup[cpu->cleanup_depth++] = (CleanupItem){ ch, 0 };
    }
    cpu->r[0] = ch;
    return true;
}

bool decomp_groovech_new_l(Cpu *cpu) {
    cpu->r[0] = groovech_new_l(cpu->r[0], cpu->r[1]);
    return true;
}

bool decomp_groovech_construct_l(Cpu *cpu) {
    CGrooveChannel *ch = GUEST_PTR(CGrooveChannel, cpu->r[0]);
    ch->iNumGroovelets = cpu->r[1];
    ch->iGroovelets    = guest_alloc_zero(cpu->r[1] * 4u);
    return true;
}

bool decomp_groovech_ctor(Cpu *cpu) {
    CGrooveChannel *ch = GUEST_PTR(CGrooveChannel, cpu->r[0]);
    memset(ch, 0, sizeof(*ch));
    ch->vtable       = VTABLE_CGROOVECHANNEL;
    ch->iMode        = 3;
    ch->iRandSeedPtr = cpu->r[1];
    return true;
}

bool decomp_groovech_dtor(Cpu *cpu) {
    groovech_dtor(cpu->r[0], cpu->r[1]);
    return true;
}

bool decomp_groovech_alloc_states(Cpu *cpu) {
    cpu->r[0] = groovech_alloc_states(cpu->r[0], cpu->r[1]);
    return true;
}

bool decomp_groovech_create_groovelet(Cpu *cpu) {
    cpu->r[0] = groovech_create_groovelet(cpu->r[0], cpu->r[1], cpu->r[2]);
    return true;
}

bool decomp_groovech_next_sample(Cpu *cpu) {
    cpu->r[0] = groovech_next_sample(cpu->r[0], cpu->r[1]);
    return true;
}

bool decomp_groovech_reset(Cpu *cpu) {
    groovech_reset(cpu->r[0]);
    return true;
}

bool decomp_groove_new_lc(Cpu *cpu) {
    uint32_t ptr = 0, len = 0;
    des8_from_regs(cpu->r[1], cpu->r[2], cpu->r[3], &ptr, &len);
    uint32_t g = groove_new_l(cpu->r[0], ptr, len, mem_r32(cpu->r[13]));
    if (cpu->cleanup_depth < MAX_CLEANUP_ITEMS) {
        cpu->cleanup[cpu->cleanup_depth++] = (CleanupItem){ g, 0 };
    }
    cpu->r[0] = g;
    return true;
}

bool decomp_groove_new_l(Cpu *cpu) {
    uint32_t ptr = 0, len = 0;
    des8_from_regs(cpu->r[1], cpu->r[2], cpu->r[3], &ptr, &len);
    cpu->r[0] = groove_new_l(cpu->r[0], ptr, len, mem_r32(cpu->r[13]));
    return true;
}

bool decomp_groove_ctor(Cpu *cpu) {
    CGroove *g = GUEST_PTR(CGroove, cpu->r[0]);
    g->vtable       = VTABLE_CGROOVE;
    g->iChannels    = 0;
    g->iNumChannels = 0;
    g->iMasterChIdx = 0;
    return true;
}

bool decomp_groove_construct_l(Cpu *cpu) {
    uint32_t ptr = 0, len = 0;
    des8_from_regs(cpu->r[2], cpu->r[3], mem_r32(cpu->r[13]), &ptr, &len);
    CGroove *g = GUEST_PTR(CGroove, cpu->r[0]);
    g->iNumChannels = cpu->r[1];
    g->iChannels    = guest_alloc_zero(cpu->r[1] * 4u);
    g->iMasterChIdx = 0;
    uint32_t t1 = sym_tick_count();
    uint32_t t2 = sym_tick_count();
    g->iRandSeedLo = ~t2;
    g->iRandSeedHi = t1;
    groove_parse_script(cpu->r[0], mem_r32(cpu->r[13] + 4u), ptr, len);
    return true;
}

bool decomp_groove_construct_l_inner(Cpu *cpu) {
    return decomp_groove_construct_l(cpu);
}

bool decomp_groove_dtor(Cpu *cpu) {
    groove_dtor(cpu->r[0], cpu->r[1]);
    return true;
}

bool decomp_groove_next_sample(Cpu *cpu) {
    cpu->r[0] = groove_next_sample(cpu->r[0], cpu->r[1]);
    return true;
}

bool decomp_groove_create_channel(Cpu *cpu) {
    cpu->r[0] = groove_create_channel(cpu->r[0], cpu->r[1], cpu->r[2]);
    return true;
}

bool decomp_groove_clear_master_ticked(Cpu *cpu) {
    groove_clear_master_ticked(cpu->r[0]);
    return true;
}

bool decomp_groove_is_master_ticked(Cpu *cpu) {
    cpu->r[0] = groove_is_master_ticked(cpu->r[0]);
    return true;
}

bool decomp_groove_consume_pending(Cpu *cpu) {
    cpu->r[0] = groove_consume_pending(cpu->r[0], cpu->r[1]);
    return true;
}

bool decomp_groove_set_pending(Cpu *cpu) {
    groove_set_pending(cpu->r[0], cpu->r[1]);
    return true;
}

bool decomp_groove_reset_all(Cpu *cpu) {
    groove_reset_all(cpu->r[0]);
    return true;
}

bool decomp_mixer_alloc_buffers_l(Cpu *cpu) {
    mixer_alloc_buffers_l(cpu->r[0]);
    return true;
}

bool decomp_mixer_free_buffers(Cpu *cpu) {
    mixer_free_buffers(cpu->r[0]);
    return true;
}

bool decomp_mixer_play_sample(Cpu *cpu) {
    audio_mixer_play_sample(cpu->r[0], cpu->r[1], (uint8_t)cpu->r[2]);
    return true;
}

bool decomp_mixer_stop_sample_id(Cpu *cpu) {
    audio_mixer_stop_sample_id(cpu->r[0], (int32_t)cpu->r[1]);
    return true;
}

bool decomp_mixer_is_sample_playing(Cpu *cpu) {
    cpu->r[0] = (uint32_t)audio_mixer_is_sample_playing(cpu->r[0], (int32_t)cpu->r[1]);
    return true;
}

bool decomp_mixer_start_channel(Cpu *cpu) {
    mixer_start_channel(GUEST_PTR(CAudioMixer, cpu->r[0]),
                        GUEST_PTR(TMixerChannel, cpu->r[1]),
                        cpu->r[2], (uint8_t)cpu->r[3]);
    return true;
}

bool decomp_mixer_copy_chunk(Cpu *cpu) {
    cpu->r[0] = (uint32_t)mixer_copy_chunk(cpu->r[1], GUEST_PTR(TMixerChannel, cpu->r[2]));
    return true;
}

bool decomp_mixer_mix_next_buffer(Cpu *cpu) {
    audio_mixer_mix_next_buffer(cpu->r[0]);
    return true;
}

bool decomp_mixer_load_adpcm_l(Cpu *cpu) {
    char fname[256];
    des16_to_cstr(cpu->r[1], fname, sizeof(fname));
    cpu->r[0] = audio_mixer_load_adpcm_l(cpu, cpu->r[0], fname, (int32_t)cpu->r[2]);
    return true;
}

bool decomp_mixer_stop_channel(Cpu *cpu) {
    mixer_stop_channel(cpu->r[0], cpu->r[1]);
    return true;
}

bool decomp_mixer_stop_all_sfx(Cpu *cpu) {
    audio_mixer_stop_all_sfx(cpu->r[0]);
    return true;
}

bool decomp_mixer_stop_groove(Cpu *cpu) {
    audio_mixer_stop_groove(cpu->r[0]);
    return true;
}

bool decomp_groove_parse_script(Cpu *cpu) {
    uint32_t ptr = 0, len = 0;
    des8_from_regs(cpu->r[2], cpu->r[3], mem_r32(cpu->r[13]), &ptr, &len);
    cpu->r[0] = (uint32_t)groove_parse_script(cpu->r[0], cpu->r[1], ptr, len);
    return true;
}

bool decomp_groove_parse_script_inner(Cpu *cpu) {
    return decomp_groove_parse_script(cpu);
}

bool decomp_groove_parse_noop(Cpu *cpu) {
    (void)cpu;
    return true;
}

bool decomp_mixer_load_sample_bank_l(Cpu *cpu) {
    uint32_t mixer_addr = cpu->r[0];
    CAudioMixer *m = GUEST_PTR(CAudioMixer, mixer_addr);
    if (m->iSampleBank) {
        samplebank_dtor(m->iSampleBank, 3);
        m->iSampleBank = 0;
    }
    uint32_t ptr = 0, len = 0;
    des8_from_regs(cpu->r[1], cpu->r[2], cpu->r[3], &ptr, &len);
    uint32_t bank_addr = guest_alloc_zero(sizeof(CSampleBank));
    GUEST_PTR(CSampleBank, bank_addr)->vtable = VTABLE_CSAMPLEBANK;
    samplebank_construct_l(cpu, bank_addr, ptr, len, mixer_addr);
    m->iSampleBank = bank_addr;
    return true;
}

bool decomp_samplebank_ctor(Cpu *cpu) {
    CSampleBank *b = GUEST_PTR(CSampleBank, cpu->r[0]);
    b->vtable   = VTABLE_CSAMPLEBANK;
    b->iSamples = 0;
    b->iNames   = 0;
    b->iCount   = 0;
    return true;
}

bool decomp_samplebank_new_l(Cpu *cpu) {
    uint32_t ptr = 0, len = 0;
    des8_from_regs(cpu->r[0], cpu->r[1], cpu->r[2], &ptr, &len);
    uint32_t bank_addr = guest_alloc_zero(sizeof(CSampleBank));
    GUEST_PTR(CSampleBank, bank_addr)->vtable = VTABLE_CSAMPLEBANK;
    samplebank_construct_l(cpu, bank_addr, ptr, len, cpu->r[3]);
    cpu->r[0] = bank_addr;
    return true;
}

bool decomp_samplebank_new_lc(Cpu *cpu) {
    decomp_samplebank_new_l(cpu);
    if (cpu->cleanup_depth < MAX_CLEANUP_ITEMS) {
        cpu->cleanup[cpu->cleanup_depth++] = (CleanupItem){ cpu->r[0], 0 };
    }
    return true;
}

bool decomp_samplebank_construct_l(Cpu *cpu) {
    uint32_t ptr = 0, len = 0;
    des8_from_regs(cpu->r[1], cpu->r[2], cpu->r[3], &ptr, &len);
    samplebank_construct_l(cpu, cpu->r[0], ptr, len, mem_r32(cpu->r[13]));
    return true;
}

bool decomp_samplebank_dtor(Cpu *cpu) {
    samplebank_dtor(cpu->r[0], cpu->r[1]);
    return true;
}

bool decomp_samplebank_find_name16(Cpu *cpu) {
    cpu->r[0] = samplebank_find_name16(cpu->r[0], cpu->r[1]);
    return true;
}

bool decomp_samplebank_get_sample(Cpu *cpu) {
    cpu->r[0] = samplebank_get_sample(cpu->r[0], (int32_t)cpu->r[1]);
    return true;
}

bool decomp_csample_dtor(Cpu *cpu) {
    csample_dtor(cpu->r[0], cpu->r[1]);
    return true;
}

bool decomp_mixer_cb_buf_copied_thunk(Cpu *cpu) {
    cpu->r[0] -= 4u;
    return decomp_mixer_maosc_buf_copied(cpu);
}

bool decomp_mixer_cb_open_complete_thunk(Cpu *cpu) {
    cpu->r[0] -= 4u;
    return decomp_mixer_maosc_open_complete(cpu);
}

bool decomp_mixer_cb_play_complete_thunk(Cpu *cpu) {
    uint32_t mixer_addr = cpu->r[0] - 4u;
    int32_t err = (int32_t)cpu->r[1];
    CAudioMixer *m = GUEST_PTR(CAudioMixer, mixer_addr);
    if (err == -10 || err == -13 || err == -14) {
        m->iUnderflowed = 1;
    }
    m->iStreamState = 1;
    return true;
}

/* ================= Engine Audio Manager Wrappers ================= */
bool decomp_eng_set_mixer(Cpu *cpu) {
    mem_w32(cpu->r[0] + 0x298u, cpu->r[1]);
    return true;
}

bool decomp_eng_init_audio_l(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    uint32_t mixer_addr = mem_r32(eng + 0x298u);
    if (mixer_addr) {
        audio_mixer_set_volume(cpu, mixer_addr, (int32_t)mem_r32(eng + 0x70u));

        uint32_t ptr = 0, len = 0;
        pak_find_entry(eng, "grooveBank.txt", &ptr, &len);
        CAudioMixer *m = GUEST_PTR(CAudioMixer, mixer_addr);
        if (m->iSampleBank) {
            samplebank_dtor(m->iSampleBank, 3);
            m->iSampleBank = 0;
        }
        uint32_t bank = guest_alloc_zero(sizeof(CSampleBank));
        GUEST_PTR(CSampleBank, bank)->vtable = VTABLE_CSAMPLEBANK;
        samplebank_construct_l(cpu, bank, ptr, len, mixer_addr);
        m->iSampleBank = bank;

        pak_find_entry(eng, "grooveMaster.txt", &ptr, &len);
        eng_load_groove_master_l(eng, ptr, len);

        pak_find_entry(eng, "menu_1.txt", &ptr, &len);
        mem_w32(eng + 0x2F4u, groove_new_l(3, ptr, len, mixer_addr));

        pak_find_entry(eng, "game_end_1.txt", &ptr, &len);
        mem_w32(eng + 0x2F8u, groove_new_l(3, ptr, len, mixer_addr));

        for (int i = 0; i < 21; i++) {
            uint32_t s = audio_mixer_load_adpcm_l(cpu, mixer_addr, kSfxTable[i].file, kSfxTable[i].id);
            mem_w32(eng + 0x29Cu + (uint32_t)kSfxTable[i].id * 4u, s);
        }

        eng_apply_audio_volumes(cpu, eng);
    }

    /* Unmount audio PAKs 6R45-ZZ04.PAK and 6R45-ZZ05.PAK (sub_1006F5D0) */
    uint32_t des = guest_alloc(8);
    mem_w32(des + 0, (1u << 28) | 13u);
    mem_w32(des + 4, 0x1009655Cu); /* L"6R45-ZZ04.PAK" */
    guest_call(cpu, 0x1006F5D0u, eng, des, 0, 0);
    mem_w32(des + 4, 0x10096578u); /* L"6R45-ZZ05.PAK" */
    guest_call(cpu, 0x1006F5D0u, eng, des, 0, 0);
    guest_free(des);
    return true;
}

bool decomp_eng_load_groove_master_l(Cpu *cpu) {
    uint32_t ptr = 0, len = 0;
    des8_from_regs(cpu->r[1], cpu->r[2], cpu->r[3], &ptr, &len);
    eng_load_groove_master_l(cpu->r[0], ptr, len);
    return true;
}

bool decomp_eng_load_sfx_l(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    uint32_t mixer_addr = mem_r32(eng + 0x298u);
    for (int i = 0; i < 21; i++) {
        uint32_t s = audio_mixer_load_adpcm_l(cpu, mixer_addr, kSfxTable[i].file, kSfxTable[i].id);
        mem_w32(eng + 0x29Cu + (uint32_t)kSfxTable[i].id * 4u, s);
    }
    return true;
}

bool decomp_eng_free_audio(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    for (int i = 0; i < 21; i++) {
        uint32_t s = mem_r32(eng + 0x29Cu + (uint32_t)i * 4u);
        if (s) {
            csample_dtor(s, 3);
            mem_w32(eng + 0x29Cu + (uint32_t)i * 4u, 0);
        }
    }
    uint32_t grooves = mem_r32(eng + 0x2F0u);
    if (grooves) {
        int32_t n = (int32_t)mem_r32(eng + 0x300u);
        for (int32_t i = 0; i < n; i++) {
            uint32_t g = mem_r32(grooves + (uint32_t)i * 4u);
            if (g) {
                groove_dtor(g, 3);
                mem_w32(grooves + (uint32_t)i * 4u, 0);
            }
        }
        guest_free(grooves);
        mem_w32(eng + 0x2F0u, 0);
    }
    uint32_t thresh = mem_r32(eng + 0x2FCu);
    if (thresh) { guest_free(thresh); mem_w32(eng + 0x2FCu, 0); }
    uint32_t g_menu = mem_r32(eng + 0x2F4u);
    if (g_menu) { groove_dtor(g_menu, 3); mem_w32(eng + 0x2F4u, 0); }
    uint32_t g_end  = mem_r32(eng + 0x2F8u);
    if (g_end)  { groove_dtor(g_end,  3); mem_w32(eng + 0x2F8u, 0); }
    return true;
}

bool decomp_eng_restart_audio(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    uint32_t mixer_addr = mem_r32(eng + 0x298u);
    if (!mixer_addr) return true;
    if (!mem_r8(eng + 0x7Cu) && !mem_r8(eng + 0x7Du)) return true;
    audio_mixer_stop(cpu, mixer_addr);
    audio_mixer_resume(cpu, mixer_addr);
    return true;
}

bool decomp_eng_select_music_level(Cpu *cpu) {
    uint32_t eng   = cpu->r[0];
    int32_t  param = (int32_t)cpu->r[1];
    uint32_t mixer_addr = mem_r32(eng + 0x298u);
    if (!mixer_addr || !mem_r8(eng + 0x7Du)) return true;

    uint32_t grooves = mem_r32(eng + 0x2F0u);
    uint32_t thresh  = mem_r32(eng + 0x2FCu);
    int32_t  count   = (int32_t)mem_r32(eng + 0x300u);
    uint32_t chosen  = mem_r32(grooves);

    if (param & 0x2000) {
        for (int32_t i = 0; i < count; i++) {
            if ((int32_t)mem_r32(thresh + (uint32_t)i * 4u) == 0x50) {
                chosen = mem_r32(grooves + (uint32_t)i * 4u);
                break;
            }
        }
    } else {
        for (int32_t i = 0; i < count; i++) {
            int32_t t = (int32_t)mem_r32(thresh + (uint32_t)i * 4u);
            if (t > 100 || t > param) break;
            chosen = mem_r32(grooves + (uint32_t)i * 4u);
        }
    }
    if (chosen) audio_mixer_set_groove(mixer_addr, chosen);
    return true;
}

bool decomp_eng_select_music_speed(Cpu *cpu) {
    uint32_t eng   = cpu->r[0];
    int32_t  param = (int32_t)cpu->r[1];
    uint32_t mixer_addr = mem_r32(eng + 0x298u);
    if (!mixer_addr || !mem_r8(eng + 0x7Du)) return true;

    uint32_t grooves = mem_r32(eng + 0x2F0u);
    uint32_t thresh  = mem_r32(eng + 0x2FCu);
    int32_t  count   = (int32_t)mem_r32(eng + 0x300u);
    uint32_t chosen  = mem_r32(grooves);

    for (int32_t i = 0; i < count; i++) {
        int32_t t = (int32_t)mem_r32(thresh + (uint32_t)i * 4u);
        if (t > 100) {
            if (t - 100 > param) break;
            chosen = mem_r32(grooves + (uint32_t)i * 4u);
        }
    }
    if (chosen) audio_mixer_set_groove(mixer_addr, chosen);
    return true;
}

bool decomp_eng_apply_audio_volumes(Cpu *cpu) {
    eng_apply_audio_volumes(cpu, cpu->r[0]);
    return true;
}

bool decomp_eng_is_audio_enabled(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    if ((int32_t)mem_r32(eng + 0x70u) == 1) {
        cpu->r[0] = 0;
        return true;
    }
    cpu->r[0] = (mem_r8(eng + 0x7Cu) || mem_r8(eng + 0x7Du)) ? 1u : 0u;
    return true;
}

bool decomp_eng_sync_master_vol(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    uint32_t mixer_addr = mem_r32(eng + 0x298u);
    if (!mixer_addr) return true;
    if (!mem_r8(eng + 0x7Cu) && !mem_r8(eng + 0x7Du)) return true;
    audio_mixer_set_volume(cpu, mixer_addr, (int32_t)mem_r32(eng + 0x70u));
    return true;
}

bool decomp_eng_stop_all_audio(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    uint32_t mixer_addr = mem_r32(eng + 0x298u);
    if (!mixer_addr) return true;
    if (mem_r8(eng + 0x7Du)) audio_mixer_stop_groove(mixer_addr);
    if (mem_r8(eng + 0x7Cu)) audio_mixer_stop_all_sfx(mixer_addr);
    return true;
}

bool decomp_eng_stop_sfx(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    uint32_t mixer_addr = mem_r32(eng + 0x298u);
    if (!mixer_addr || mem_r16(eng + 0x7Cu) == 0) return true;
    audio_mixer_stop_sample_id(mixer_addr, (int32_t)cpu->r[1]);
    return true;
}

bool decomp_eng_is_sfx_playing(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    uint32_t mixer_addr = mem_r32(eng + 0x298u);
    if (!mixer_addr || mem_r16(eng + 0x7Cu) == 0) {
        cpu->r[0] = 0;
        return true;
    }
    cpu->r[0] = (uint32_t)audio_mixer_is_sample_playing(mixer_addr, (int32_t)cpu->r[1]);
    return true;
}

bool decomp_eng_stop_gameplay_sfx(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    uint32_t mixer_addr = mem_r32(eng + 0x298u);
    if (!mixer_addr || mem_r16(eng + 0x7Cu) == 0) return true;
    audio_mixer_stop_sample_id(mixer_addr, 4);
    audio_mixer_stop_sample_id(mixer_addr, 15);
    audio_mixer_stop_sample_id(mixer_addr, 6);
    audio_mixer_stop_sample_id(mixer_addr, 2);
    return true;
}
