#ifndef SNAKES_AUDIO_HQ_H
#define SNAKES_AUDIO_HQ_H

#include <stdint.h>

/* High-quality audio upsampler & reconstruction filter:
   Converts Snakes' 8 kHz mono S16 PCM stream -> 44.1 kHz stereo S16 using
   4-point Catmull-Rom cubic interpolation, 2-pole Butterworth low-pass
   reconstruction (~3.6 kHz cutoff to remove 8 kHz ZOH aliasing), and
   subtle Haas stereo widening. */

#define AUDIO_HQ_RATE 44100
#define AUDIO_HQ_CH   2

void audio_hq_reset(void);

/* Resample `in_samples` mono S16 samples at `in_rate` Hz into interleaved stereo S16
   `out_stereo` (capacity `max_out_frames` stereo frames). Returns number of stereo frames written. */
int audio_hq_process(const int16_t *in_samples, int in_count, int in_rate,
                     int16_t *out_stereo, int max_out_frames);

#endif /* SNAKES_AUDIO_HQ_H */
