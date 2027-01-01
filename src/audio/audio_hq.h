#ifndef SNAKES_AUDIO_HQ_H
#define SNAKES_AUDIO_HQ_H

#include <stdbool.h>
#include <stdint.h>

/*
 * High-Quality Multi-Stem Polyphonic Stereo Audio Engine (44.1 kHz Stereo S16)
 *
 * Replaces the original N-Gage 4-channel 8 kHz integer mixer when HD Audio is enabled
 * (preserving 100% bit-exact original 8 kHz mono output when --raw-audio / F7 is off):
 *  - 3 uninterrupted Groove music stems (never preempted by SFX) + 12 polyphonic SFX voices
 *  - Full-precision unscaled 16-bit PCM mixed in 32-bit float with 3 ms de-click crossfades
 *  - Musical L/C/R stereo soundstage & restrained balance lift for buried melodic stems
 *  - Per-voice 4-point Catmull-Rom cubic resampling -> 4th-order 3.75 kHz anti-imaging LPF
 *  - Band-limited 4-9.2 kHz harmonic exciter + warm bass low-shelf + sub-bass mono anchor
 *  - Optional stereo Schroeder/Freeverb cyber-arcade room reverb (dry bass, luminous mids/highs)
 *  - Linked stereo transparent peak limiter, DC blocker, and smooth host volume/ducking ramps
 */

#define AUDIO_HQ_RATE       44100
#define AUDIO_HQ_CH         2
#define AUDIO_HQ_MAX_FRAMES 4096

void audio_hq_reset(void);

/* Sync Symbian in-game sliders (1..8, 1=off) and host master volume / Android focus ducking */
void audio_hq_set_game_volumes(int music_vol, int sfx_vol, int master_vol);
void audio_hq_set_master_vol_only(int master_vol);
void audio_hq_set_host_gain(float user_vol_0_to_1, float duck_0_to_1);
void audio_hq_set_reverb_enabled(bool enabled);

/* 12-voice polyphonic SFX bank (used by CAudioMixer when g_cfg.hq_audio is enabled) */
void audio_hq_play_sfx(uint32_t sample_addr, int32_t sfx_id, uint8_t loops);
void audio_hq_stop_sfx_id(int32_t sfx_id);
void audio_hq_stop_all_sfx(void);
bool audio_hq_is_sfx_playing(int32_t sfx_id);
void audio_hq_clear_groove_stems(void);

/* Render one Groove chunk (num_in_samples @ in_rate Hz) from the 3 unscaled music stems
 * + active polyphonic SFX pool into internal 44.1 kHz interleaved stereo buffer.
 * `seam_pos[c]` is the sample offset [0..num_in_samples-1] of a loop wrap or groovelet switch
 * inside the block (or -1 if none), triggering a smooth 3 ms micro-crossfade. */
void audio_hq_mix_multistem_frame(const int16_t *stem_pcm[3],
                                  const int16_t  stem_prev_tail[3],
                                  const char    *stem_name[3],
                                  const int      seam_pos[3],
                                  int            num_in_samples,
                                  int            in_rate);

/* Consume rendered 44.1 kHz stereo frames inside CMdaAudioOutputStream::WriteL() */
bool audio_hq_consume_rendered(const int16_t **out_stereo, int *out_frames);

/* Fallback mono-to-stereo upsampler (used if raw mono PCM bypasses CAudioMixer) */
int audio_hq_process(const int16_t *in_samples, int in_count, int in_rate,
                     int16_t *out_stereo, int max_out_frames);

#endif /* SNAKES_AUDIO_HQ_H */
