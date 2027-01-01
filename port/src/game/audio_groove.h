#ifndef SNAKES_DECOMP_AUDIO_GROOVE_H
#define SNAKES_DECOMP_AUDIO_GROOVE_H

#include "snakes_types.h"
#include "../runtime/cpu.h"

/* ================= Exact Guest Struct Layouts ================= */
#define VTABLE_CAUDIOMIXER      0x1009BCF8u
#define VTABLE_CAUDIOMIXER_CB   0x1009BD04u
#define VTABLE_CGROOVELET       0x1009B2E4u
#define VTABLE_CGROOVESTATE     0x1009B6A4u
#define VTABLE_CGROOVECHANNEL   0x1009B824u
#define VTABLE_CGROOVE          0x1009B5F0u
#define VTABLE_CSAMPLEBANK      0x1009B44Cu
#define VTABLE_CSAMPLE          0x1009C420u

typedef struct TAdpcmState {
    int16_t prev_sample;
    uint8_t step_index;
    uint8_t pad;
} TAdpcmState;

/* CSample (0x120 bytes) */
typedef struct CSample {
    uint32_t vtable;            /* +0x00 (0x1009C420) */
    int32_t  iAdpcmBytes;       /* +0x04 (PCM16 samples = iAdpcmBytes * 2; PCM bytes = iAdpcmBytes * 4) */
    int32_t  iId;               /* +0x08 (0..20 for SFX, -1 for Groove bank) */
    uint32_t iNameLenType;      /* +0x0C (TBuf16<0x80>: len | (EBuf << 28)) */
    uint32_t iNameMaxLen;       /* +0x10 (0x80) */
    uint16_t iNameChars[128];   /* +0x14..+0x113 */
    uint32_t iScaledPcmPtr;     /* +0x114 (guest int16_t* volume-scaled PCM; 0 for NULL silence) */
    uint32_t iOrigPcmPtr;       /* +0x118 (guest int16_t* unscaled PCM backup) */
    int32_t  iVolApplied;       /* +0x11C */
} CSample;

_Static_assert(sizeof(CSample) == 0x120, "CSample must be 0x120 bytes");
_Static_assert(offsetof(CSample, iScaledPcmPtr) == 0x114, "CSample::iScaledPcmPtr offset");

/* TMixerChannel (0x20 bytes) */
typedef struct TMixerChannel {
    uint32_t iSample;           /* +0x00 (CSample*) */
    int32_t  iTotalBytes;       /* +0x04 (iAdpcmBytes << 2) */
    int32_t  iPosBytes;         /* +0x08 */
    int32_t  iUnused0C;         /* +0x0C */
    int32_t  iChunkWords;       /* +0x10 (4-byte word count = iBufBytes >> 2) */
    uint16_t iPad14;            /* +0x14 */
    uint8_t  iPad16;            /* +0x16 */
    uint8_t  iPad17;            /* +0x17 */
    uint8_t  iLoopCount;        /* +0x18 (1 = once, 0xFF = infinite) */
    uint8_t  iLoopsLeft;        /* +0x19 */
    uint8_t  iIsGroove;         /* +0x1A */
    uint8_t  iActive;           /* +0x1B */
    uint8_t  iPreempted;        /* +0x1C (SFX preempted Groove channel; backup in iBackupCh) */
    uint8_t  iPad1D[3];         /* +0x1D..+0x1F */
} TMixerChannel;

_Static_assert(sizeof(TMixerChannel) == 0x20, "TMixerChannel must be 0x20 bytes");

/* CAudioMixer (0x188 bytes) */
typedef struct CAudioMixer {
    uint32_t      vtable;           /* +0x00 (0x1009BCF8) */
    uint32_t      vtable_cb;        /* +0x04 (0x1009BD04, MMdaAudioOutputStreamCallback) */
    uint32_t      iPakMgr;          /* +0x08 (CPakManager*) */
    int32_t       iBufBytes;        /* +0x0C */
    int32_t       iHwVolume;        /* +0x10 */
    int32_t       iUserVolume;      /* +0x14 */
    TMixerChannel iChannels[4];     /* +0x18..+0x97 */
    TMixerChannel iBackupCh[4];     /* +0x98..+0x117 */
    uint32_t      iField118;        /* +0x118 */
    uint32_t      iField11C;        /* +0x11C */
    int32_t       iStreamState;     /* +0x120 (0=init, 1=open, 2=playing, 3=stopped) */
    uint32_t      iOutDes[3];       /* +0x124..+0x12F (TPtr8 to iMixBuf) */
    uint32_t      iStream;          /* +0x130 (CMdaAudioOutputStream*) */
    uint8_t       iSettings[0x2C];  /* +0x134..+0x15F (TMdaAudioDataSettings pkg) */
    uint32_t      iCoeEnv;          /* +0x160 */
    uint32_t      iMixBuf;          /* +0x164 (guest int16_t*) */
    uint32_t      iChScratchPtrs;   /* +0x168 (guest uint32_t[4]) */
    uint32_t      iChMixPtrs;       /* +0x16C (guest uint32_t[4]) */
    uint32_t      iPad170;          /* +0x170 */
    uint32_t      iTmpBuf174;       /* +0x174 */
    uint32_t      iActiveGroove;    /* +0x178 (CGroove*) */
    int32_t       iUnderflowed;     /* +0x17C */
    uint32_t      iSampleBank;      /* +0x180 (CSampleBank*) */
    uint8_t       iStopPending;     /* +0x184 */
    uint8_t       iPad185[3];
} CAudioMixer;

_Static_assert(sizeof(CAudioMixer) == 0x188, "CAudioMixer must be 0x188 bytes");
_Static_assert(offsetof(CAudioMixer, iChannels)     == 0x18,  "iChannels offset");
_Static_assert(offsetof(CAudioMixer, iBackupCh)     == 0x98,  "iBackupCh offset");
_Static_assert(offsetof(CAudioMixer, iStreamState)  == 0x120, "iStreamState offset");
_Static_assert(offsetof(CAudioMixer, iStream)       == 0x130, "iStream offset");
_Static_assert(offsetof(CAudioMixer, iMixBuf)       == 0x164, "iMixBuf offset");
_Static_assert(offsetof(CAudioMixer, iActiveGroove) == 0x178, "iActiveGroove offset");
_Static_assert(offsetof(CAudioMixer, iSampleBank)   == 0x180, "iSampleBank offset");
_Static_assert(offsetof(CAudioMixer, iStopPending)  == 0x184, "iStopPending offset");

/* CGroovelet (0x10 bytes) */
typedef struct CGroovelet {
    uint32_t vtable;            /* +0x00 (0x1009B2E4) */
    uint32_t iSamples;          /* +0x04 (guest CSample**) */
    uint32_t iCount;            /* +0x08 */
    uint32_t iCursor;           /* +0x0C */
} CGroovelet;

_Static_assert(sizeof(CGroovelet) == 0x10, "CGroovelet must be 0x10 bytes");

/* CGrooveState (0x1C bytes) */
typedef struct CGrooveState {
    uint32_t vtable;            /* +0x00 (0x1009B6A4) */
    uint32_t iGrooveletIdx;     /* +0x04 */
    uint8_t  iNextState[20];    /* +0x08..+0x1B (20 buckets = 5% increments) */
} CGrooveState;

_Static_assert(sizeof(CGrooveState) == 0x1C, "CGrooveState must be 0x1C bytes");

/* CGrooveChannel (0x2C bytes) */
typedef struct CGrooveChannel {
    uint32_t vtable;            /* +0x00 (0x1009B824) */
    uint32_t iMode;             /* +0x04 (0=seq, 1=rand, 2=fixed, 3=Markov) */
    uint32_t iGroovelets;       /* +0x08 (guest CGroovelet**) */
    uint32_t iStates;           /* +0x0C (guest CGrooveState* vec-new array with count at -4) */
    uint32_t iCurState;         /* +0x10 */
    uint32_t iNumStates;        /* +0x14 */
    uint32_t iNumGroovelets;    /* +0x18 */
    uint32_t iFixedGroovelet;   /* +0x1C */
    uint32_t iCurGroovelet;     /* +0x20 */
    uint8_t  iPad24;            /* +0x24 */
    uint8_t  iMasterTicked;     /* +0x25 */
    uint8_t  iPendingRefill;    /* +0x26 */
    uint8_t  iPad27;            /* +0x27 */
    uint32_t iRandSeedPtr;      /* +0x28 (guest int64_t* into CGroove::iRandSeed) */
} CGrooveChannel;

_Static_assert(sizeof(CGrooveChannel) == 0x2C, "CGrooveChannel must be 0x2C bytes");

/* CGroove (0x1C bytes) */
typedef struct CGroove {
    uint32_t vtable;            /* +0x00 (0x1009B5F0) */
    uint32_t iParseScratch;     /* +0x04 */
    uint32_t iChannels;         /* +0x08 (guest CGrooveChannel**) */
    uint32_t iNumChannels;      /* +0x0C */
    uint32_t iMasterChIdx;      /* +0x10 */
    uint32_t iRandSeedLo;       /* +0x14 */
    uint32_t iRandSeedHi;       /* +0x18 */
} CGroove;

_Static_assert(sizeof(CGroove) == 0x1C, "CGroove must be 0x1C bytes");

/* CSampleBank (0x10 bytes) */
typedef struct CSampleBank {
    uint32_t vtable;            /* +0x00 (0x1009B44C) */
    uint32_t iSamples;          /* +0x04 (guest CSample**) */
    uint32_t iNames;            /* +0x08 (guest uint16_t**) */
    int32_t  iCount;            /* +0x0C (2 * num_real_samples) */
} CSampleBank;

_Static_assert(sizeof(CSampleBank) == 0x10, "CSampleBank must be 0x10 bytes");

/* ================= Standalone Decompiled API ================= */
void     adpcm_decode(const uint8_t *src, int16_t *dst, int32_t num_samples, TAdpcmState *state, uint8_t reset);
uint32_t audio_mixer_new_l(Cpu *cpu, uint32_t pak_mgr_addr, int32_t buf_bytes);
void     audio_mixer_set_volume(Cpu *cpu, uint32_t mixer_addr, int32_t vol);
void     audio_mixer_stop(Cpu *cpu, uint32_t mixer_addr);
void     audio_mixer_resume(Cpu *cpu, uint32_t mixer_addr);
void     audio_mixer_set_groove(uint32_t mixer_addr, uint32_t groove_addr);
void     audio_mixer_play_sample(uint32_t mixer_addr, uint32_t sample_addr, uint8_t loops);
void     audio_mixer_stop_sample_id(uint32_t mixer_addr, int32_t id);
int32_t  audio_mixer_is_sample_playing(uint32_t mixer_addr, int32_t id);
void     audio_mixer_mix_next_buffer(uint32_t mixer_addr);
uint32_t audio_mixer_load_adpcm_l(Cpu *cpu, uint32_t mixer_addr, const char *filename, int32_t id);
void     audio_mixer_stop_all_sfx(uint32_t mixer_addr);
void     audio_mixer_stop_groove(uint32_t mixer_addr);

/* ================= ARM ABI Bridge Wrappers ================= */
bool decomp_adpcm_decode(Cpu *cpu);                     /* 0x1008ED80 */
bool decomp_adpcm_decode_inner(Cpu *cpu);               /* 0x1008ED88 */
bool decomp_mixer_ctor(Cpu *cpu);                       /* 0x1008EEC4 */
bool decomp_mixer_dtor(Cpu *cpu);                       /* 0x1008EF78 */
bool decomp_mixer_new_l(Cpu *cpu);                      /* 0x1008EFFC */
bool decomp_mixer_construct_l(Cpu *cpu);                /* 0x1008F050 */
bool decomp_mixer_maosc_open_complete(Cpu *cpu);        /* 0x1008F0B0 */
bool decomp_mixer_set_volume(Cpu *cpu);                 /* 0x1008F170 */
bool decomp_mixer_maosc_buf_copied(Cpu *cpu);           /* 0x1008F21C */
bool decomp_mixer_stop(Cpu *cpu);                       /* 0x1008F37C */
bool decomp_mixer_resume(Cpu *cpu);                     /* 0x1008F40C */
bool decomp_mixer_recover_underflow(Cpu *cpu);          /* 0x1008F46C */
bool decomp_mixer_set_groove(Cpu *cpu);                 /* 0x1008F4B0 */

bool decomp_groovelet_new_lc(Cpu *cpu);                 /* 0x1008F598 */
bool decomp_groovelet_new_l(Cpu *cpu);                  /* 0x1008F5DC */
bool decomp_groovelet_ctor(Cpu *cpu);                   /* 0x1008F5F8 */
bool decomp_groovelet_construct_l(Cpu *cpu);            /* 0x1008F630 */
bool decomp_groovelet_dtor(Cpu *cpu);                   /* 0x1008F658 */
bool decomp_groovelet_next_sample(Cpu *cpu);            /* 0x1008F6A4 */
bool decomp_groovelet_set_sample(Cpu *cpu);             /* 0x1008F6E4 */
bool decomp_groovelet_fill_sample(Cpu *cpu);            /* 0x1008F700 */

bool decomp_groovestate_ctor(Cpu *cpu);                 /* 0x1008F72C */
bool decomp_groovestate_dtor(Cpu *cpu);                 /* 0x1008F770 */
bool decomp_groovestate_set_groovelet(Cpu *cpu);        /* 0x1008F780 */
bool decomp_groovestate_fill_range(Cpu *cpu);           /* 0x1008F788 */

bool decomp_groovech_new_lc(Cpu *cpu);                  /* 0x1008F7A8 */
bool decomp_groovech_new_l(Cpu *cpu);                   /* 0x1008F7F4 */
bool decomp_groovech_construct_l(Cpu *cpu);             /* 0x1008F810 */
bool decomp_groovech_ctor(Cpu *cpu);                    /* 0x1008F830 */
bool decomp_groovech_dtor(Cpu *cpu);                    /* 0x1008F884 */
bool decomp_groovech_alloc_states(Cpu *cpu);            /* 0x1008F960 */
bool decomp_groovech_create_groovelet(Cpu *cpu);        /* 0x1008F9D0 */
bool decomp_groovech_next_sample(Cpu *cpu);             /* 0x1008FA10 */
bool decomp_groovech_reset(Cpu *cpu);                   /* 0x1008FBCC */

bool decomp_groove_new_lc(Cpu *cpu);                    /* 0x1008FBE4 */
bool decomp_groove_new_l(Cpu *cpu);                     /* 0x1008FC5C */
bool decomp_groove_ctor(Cpu *cpu);                      /* 0x1008FCA8 */
bool decomp_groove_construct_l(Cpu *cpu);               /* 0x1008FCE0 */
bool decomp_groove_construct_l_inner(Cpu *cpu);         /* 0x1008FCE4 */
bool decomp_groove_dtor(Cpu *cpu);                      /* 0x1008FD8C */
bool decomp_groove_next_sample(Cpu *cpu);               /* 0x1008FE4C */
bool decomp_groove_create_channel(Cpu *cpu);            /* 0x1008FEC0 */
bool decomp_groove_clear_master_ticked(Cpu *cpu);       /* 0x1008FF34 */
bool decomp_groove_is_master_ticked(Cpu *cpu);          /* 0x1008FF6C */
bool decomp_groove_consume_pending(Cpu *cpu);           /* 0x1008FF98 */
bool decomp_groove_set_pending(Cpu *cpu);               /* 0x1008FFB8 */
bool decomp_groove_reset_all(Cpu *cpu);                 /* 0x1008FFD0 */

bool decomp_mixer_alloc_buffers_l(Cpu *cpu);            /* 0x10090014 */
bool decomp_mixer_free_buffers(Cpu *cpu);               /* 0x1009010C */
bool decomp_mixer_play_sample(Cpu *cpu);                /* 0x100901A4 */
bool decomp_mixer_stop_sample_id(Cpu *cpu);             /* 0x100902CC */
bool decomp_mixer_is_sample_playing(Cpu *cpu);          /* 0x10090330 */
bool decomp_mixer_start_channel(Cpu *cpu);              /* 0x10090398 */
bool decomp_mixer_copy_chunk(Cpu *cpu);                 /* 0x10090404 */
bool decomp_mixer_mix_next_buffer(Cpu *cpu);            /* 0x10090480 */
bool decomp_mixer_load_adpcm_l(Cpu *cpu);               /* 0x1009085C */
bool decomp_mixer_stop_channel(Cpu *cpu);               /* 0x100909B8 */
bool decomp_mixer_stop_all_sfx(Cpu *cpu);               /* 0x100909F4 */
bool decomp_mixer_stop_groove(Cpu *cpu);                /* 0x10090A20 */

bool decomp_groove_parse_script(Cpu *cpu);              /* 0x10090A80 */
bool decomp_groove_parse_script_inner(Cpu *cpu);        /* 0x10090A84 */
bool decomp_groove_parse_noop(Cpu *cpu);                /* unused sub-parsers */

bool decomp_mixer_load_sample_bank_l(Cpu *cpu);         /* 0x10091D08 */
bool decomp_samplebank_ctor(Cpu *cpu);                  /* 0x10091D60 */
bool decomp_samplebank_new_l(Cpu *cpu);                 /* 0x10091D98 */
bool decomp_samplebank_new_lc(Cpu *cpu);                /* 0x10091DCC */
bool decomp_samplebank_construct_l(Cpu *cpu);           /* 0x10091E34 */
bool decomp_samplebank_dtor(Cpu *cpu);                  /* 0x100921BC */
bool decomp_samplebank_find_name16(Cpu *cpu);           /* 0x100922B8 */
bool decomp_samplebank_get_sample(Cpu *cpu);            /* 0x10092358 */

bool decomp_csample_dtor(Cpu *cpu);                     /* 0x10094B14 */
bool decomp_mixer_cb_buf_copied_thunk(Cpu *cpu);        /* 0x10094DFC */
bool decomp_mixer_cb_open_complete_thunk(Cpu *cpu);     /* 0x10094E04 */
bool decomp_mixer_cb_play_complete_thunk(Cpu *cpu);     /* 0x10094E0C */

/* Engine Audio Manager wrappers (0x1000AAA4..0x1000B79F) */
bool decomp_eng_set_mixer(Cpu *cpu);                    /* 0x1000AAA4 */
bool decomp_eng_init_audio_l(Cpu *cpu);                 /* 0x1000AAAC */
bool decomp_eng_load_groove_master_l(Cpu *cpu);         /* 0x1000ABD8 */
bool decomp_eng_load_sfx_l(Cpu *cpu);                   /* 0x1000AE2C */
bool decomp_eng_free_audio(Cpu *cpu);                   /* 0x1000B13C */
bool decomp_eng_restart_audio(Cpu *cpu);                /* 0x1000B248 */
bool decomp_eng_select_music_level(Cpu *cpu);           /* 0x1000B2C4 */
bool decomp_eng_select_music_speed(Cpu *cpu);           /* 0x1000B388 */
bool decomp_eng_apply_audio_volumes(Cpu *cpu);          /* 0x1000B408 */
bool decomp_eng_is_audio_enabled(Cpu *cpu);             /* 0x1000B640 */
bool decomp_eng_sync_master_vol(Cpu *cpu);              /* 0x1000B678 */
bool decomp_eng_stop_all_audio(Cpu *cpu);               /* 0x1000B6AC */
bool decomp_eng_stop_sfx(Cpu *cpu);                     /* 0x1000B718 */
bool decomp_eng_is_sfx_playing(Cpu *cpu);               /* 0x1000B738 */
bool decomp_eng_stop_gameplay_sfx(Cpu *cpu);            /* 0x1000B764 */

#endif /* SNAKES_DECOMP_AUDIO_GROOVE_H */
