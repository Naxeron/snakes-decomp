#include "audio_hq.h"
#include <math.h>
#include <string.h>

/* 4-sample Catmull-Rom history + fractional phase */
static float s_hist[4];
static double s_phase = 0.0;

/* 2-pole Butterworth low-pass biquad @ 3600 Hz (fs = 44100 Hz) */
static float s_b0, s_b1, s_b2, s_a1, s_a2;
static float s_z1 = 0.0f, s_z2 = 0.0f;

/* Subtle stereo widening delay line (~9ms Haas cross-blend at 44.1 kHz = 400 samples) */
#define WIDEN_DELAY 400
static float s_delay_buf[WIDEN_DELAY];
static int   s_delay_idx = 0;

void audio_hq_reset(void) {
    memset(s_hist, 0, sizeof(s_hist));
    memset(s_delay_buf, 0, sizeof(s_delay_buf));
    s_phase = 0.0;
    s_z1 = 0.0f;
    s_z2 = 0.0f;
    s_delay_idx = 0;

    /* Compute Butterworth low-pass coefficients (fc = 3600 Hz, Q = 0.7071, fs = 44100 Hz) */
    const double fc = 3600.0;
    const double fs = (double)AUDIO_HQ_RATE;
    const double w0 = 2.0 * 3.14159265358979323846 * fc / fs;
    const double cw = cos(w0), sw = sin(w0);
    const double alpha = sw / (2.0 * 0.7071067811865476);
    const double a0 = 1.0 + alpha;
    s_b0 = (float)(((1.0 - cw) * 0.5) / a0);
    s_b1 = (float)((1.0 - cw) / a0);
    s_b2 = s_b0;
    s_a1 = (float)((-2.0 * cw) / a0);
    s_a2 = (float)((1.0 - alpha) / a0);
}

static inline float catmull_rom(float y0, float y1, float y2, float y3, float t) {
    float t2 = t * t;
    float t3 = t2 * t;
    return 0.5f * ((2.0f * y1) +
                   (-y0 + y2) * t +
                   (2.0f * y0 - 5.0f * y1 + 4.0f * y2 - y3) * t2 +
                   (-y0 + 3.0f * y1 - 3.0f * y2 + y3) * t3);
}

static inline int16_t clamp_s16(float v) {
    if (v > 32767.0f) return 32767;
    if (v < -32768.0f) return -32768;
    return (int16_t)v;
}

int audio_hq_process(const int16_t *in_samples, int in_count, int in_rate,
                     int16_t *out_stereo, int max_out_frames) {
    if (in_count <= 0 || in_rate <= 0 || max_out_frames <= 0) return 0;
    if (s_b0 == 0.0f) audio_hq_reset();

    const double step = (double)in_rate / (double)AUDIO_HQ_RATE;
    int out_frames = 0;

    for (int i = 0; i < in_count; i++) {
        /* Shift new sample into 4-point history */
        s_hist[0] = s_hist[1];
        s_hist[1] = s_hist[2];
        s_hist[2] = s_hist[3];
        s_hist[3] = (float)in_samples[i];

        while (s_phase < 1.0 && out_frames < max_out_frames) {
            float x = catmull_rom(s_hist[0], s_hist[1], s_hist[2], s_hist[3], (float)s_phase);

            /* 2-pole Butterworth reconstruction low-pass filter (Direct Form II Transposed) */
            float y = s_b0 * x + s_z1;
            s_z1 = s_b1 * x - s_a1 * y + s_z2;
            s_z2 = s_b2 * x - s_a2 * y;

            /* Subtle stereo ambience (center + 14% complementary delayed side) */
            float delayed = s_delay_buf[s_delay_idx];
            s_delay_buf[s_delay_idx] = y;
            s_delay_idx = (s_delay_idx + 1) % WIDEN_DELAY;

            float side = (y - delayed) * 0.14f;
            out_stereo[out_frames * 2 + 0] = clamp_s16(y + side);
            out_stereo[out_frames * 2 + 1] = clamp_s16(y - side);
            out_frames++;
            s_phase += step;
        }
        s_phase -= 1.0;
    }
    return out_frames;
}
