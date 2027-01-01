#include "audio_hq.h"
#include "../decomp/audio_groove.h"
#include "../runtime/mem.h"

#include <math.h>
#include <string.h>

#define HQ_PI          3.14159265358979323846
#define HQ_MAX_SFX     12
#define HQ_SEAM_XFADE  24   /* 3.0 ms @ 8 kHz micro-crossfade on groovelet/loop seams */
#define HQ_SFX_FADEIN  16   /* 2.0 ms @ 8 kHz soft fade-in */
#define HQ_SFX_FADEOUT 32   /* 4.0 ms @ 8 kHz soft fade-out on stop */

/* ================= Utility Helpers ================= */
static inline float flush_denorm(float x) {
    return (fabsf(x) < 1e-20f) ? 0.0f : x;
}

static inline float clampf_hq(float v, float lo, float hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static inline int16_t clamp_s16(float v) {
    if (v > 32767.0f) return 32767;
    if (v < -32768.0f) return -32768;
    return (int16_t)lrintf(v);
}

static bool ci_starts_with(const char *s, const char *prefix) {
    if (!s || !prefix) return false;
    while (*prefix) {
        int a = (unsigned char)*s++;
        int b = (unsigned char)*prefix++;
        if (a >= 'A' && a <= 'Z') a += 32;
        if (b >= 'A' && b <= 'Z') b += 32;
        if (a != b) return false;
    }
    return true;
}

static inline float catmull_rom(float y0, float y1, float y2, float y3, float t) {
    float t2 = t * t;
    float t3 = t2 * t;
    return 0.5f * ((2.0f * y1) +
                   (-y0 + y2) * t +
                   (2.0f * y0 - 5.0f * y1 + 4.0f * y2 - y3) * t2 +
                   (-y0 + 3.0f * y1 - 3.0f * y2 + y3) * t3);
}

/* Fast deterministic xorshift32 for gentle TPDF 16-bit output dither */
static uint32_t s_dither_rng = 0x13579BDFu;
static inline float next_tpdf_lsb(void) {
    uint32_t x = s_dither_rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    uint32_t a = x;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    s_dither_rng = x;
    /* Triangular PDF in [-0.5, +0.5] LSB */
    float r1 = (float)(a & 0xFFFFu) * (1.0f / 65536.0f);
    float r2 = (float)(x & 0xFFFFu) * (1.0f / 65536.0f);
    return (r1 - r2) * 0.5f;
}

/* ================= Biquad Filter (Direct Form II Transposed) ================= */
typedef struct Biquad {
    float b0, b1, b2, a1, a2;
    float z1, z2;
} Biquad;

static void biquad_reset(Biquad *q) {
    q->z1 = 0.0f;
    q->z2 = 0.0f;
}

static void biquad_set_lpf(Biquad *q, double fc, double Q, double fs) {
    double w0 = 2.0 * HQ_PI * fc / fs;
    double cw = cos(w0), sw = sin(w0);
    double alpha = sw / (2.0 * Q);
    double a0 = 1.0 + alpha;
    q->b0 = (float)(((1.0 - cw) * 0.5) / a0);
    q->b1 = (float)((1.0 - cw) / a0);
    q->b2 = q->b0;
    q->a1 = (float)((-2.0 * cw) / a0);
    q->a2 = (float)((1.0 - alpha) / a0);
}

static void biquad_set_hpf(Biquad *q, double fc, double Q, double fs) {
    double w0 = 2.0 * HQ_PI * fc / fs;
    double cw = cos(w0), sw = sin(w0);
    double alpha = sw / (2.0 * Q);
    double a0 = 1.0 + alpha;
    q->b0 = (float)(((1.0 + cw) * 0.5) / a0);
    q->b1 = (float)(-(1.0 + cw) / a0);
    q->b2 = q->b0;
    q->a1 = (float)((-2.0 * cw) / a0);
    q->a2 = (float)((1.0 - alpha) / a0);
}

static void biquad_set_lowshelf(Biquad *q, double fc, double gain_db, double fs) {
    double A = pow(10.0, gain_db / 40.0);
    double w0 = 2.0 * HQ_PI * fc / fs;
    double cw = cos(w0), sw = sin(w0);
    double alpha = sw * 0.7071067811865476; /* S = 1.0 */
    double sqA = 2.0 * sqrt(A) * alpha;
    double a0 = (A + 1.0) + (A - 1.0) * cw + sqA;
    q->b0 = (float)((A * ((A + 1.0) - (A - 1.0) * cw + sqA)) / a0);
    q->b1 = (float)((2.0 * A * ((A - 1.0) - (A + 1.0) * cw)) / a0);
    q->b2 = (float)((A * ((A + 1.0) - (A - 1.0) * cw - sqA)) / a0);
    q->a1 = (float)((-2.0 * ((A - 1.0) + (A + 1.0) * cw)) / a0);
    q->a2 = (float)(((A + 1.0) + (A - 1.0) * cw - sqA) / a0);
}

static inline float biquad_tick(Biquad *q, float x) {
    float y = q->b0 * x + q->z1;
    q->z1 = flush_denorm(q->b1 * x - q->a1 * y + q->z2);
    q->z2 = flush_denorm(q->b2 * x - q->a2 * y);
    return y;
}

/* ================= Per-Stem & Per-SFX Stereo Profile ================= */
typedef struct StemProfile {
    float gain;
    float pan;         /* -1.0 (L) .. +1.0 (R) */
    float width;       /* 0.0 .. 1.0 stereo decorrelation above 260 Hz */
    float reverb_send; /* 0.0 .. 1.0 send to stereo room reverb */
    float lfo_rate;    /* Hz (0 = static pan) */
    float lfo_depth;   /* pan modulation depth */
} StemProfile;

static StemProfile classify_music_stem(const char *name) {
    StemProfile p = { 1.00f, 0.00f, 0.35f, 0.18f, 0.0f, 0.0f };
    if (!name || !name[0]) return p;

    if (ci_starts_with(name, "Drums_Medium")) {
        p.gain = 0.86f; p.pan =  0.00f; p.width = 0.42f; p.reverb_send = 0.10f;
    } else if (ci_starts_with(name, "FutMed")) {
        p.gain = 0.88f; p.pan =  0.00f; p.width = 0.46f; p.reverb_send = 0.12f;
    } else if (ci_starts_with(name, "FutMin")) {
        p.gain = 0.96f; p.pan =  0.00f; p.width = 0.52f; p.reverb_send = 0.16f;
    } else if (ci_starts_with(name, "AMBSANDH")) {
        p.gain = 2.45f; p.pan =  0.00f; p.width = 0.95f; p.reverb_send = 0.48f;
        p.lfo_rate = 0.10f; p.lfo_depth = 0.28f;
    } else if (ci_starts_with(name, "DelayDecay")) {
        p.gain = 2.55f; p.pan =  0.00f; p.width = 0.88f; p.reverb_send = 0.52f;
        p.lfo_rate = 0.18f; p.lfo_depth = 0.56f;
    } else if (ci_starts_with(name, "PadMel")) {
        p.gain = 2.65f; p.pan = -0.44f; p.width = 0.78f; p.reverb_send = 0.44f;
    } else if (ci_starts_with(name, "WarHar")) {
        p.gain = 2.10f; p.pan =  0.48f; p.width = 0.72f; p.reverb_send = 0.46f;
    } else if (ci_starts_with(name, "RVSEGUIT")) {
        p.gain = 1.75f; p.pan = -0.54f; p.width = 0.74f; p.reverb_send = 0.44f;
    } else if (ci_starts_with(name, "TrevorSEQ")) {
        p.gain = 1.95f; p.pan =  0.40f; p.width = 0.62f; p.reverb_send = 0.34f;
    } else if (ci_starts_with(name, "TrevorMel")) {
        p.gain = 2.05f; p.pan =  0.44f; p.width = 0.66f; p.reverb_send = 0.38f;
    }
    return p;
}

static uint32_t s_sfx_pingpong = 0;

static StemProfile classify_sfx(int32_t sfx_id) {
    StemProfile p = { 1.00f, 0.00f, 0.28f, 0.20f, 0.0f, 0.0f };
    float alt = ((s_sfx_pingpong++ & 1u) == 0u) ? -1.0f : 1.0f;

    switch (sfx_id) {
        case 0:  /* Pickup1_2 */
            p.gain = 1.08f; p.pan = alt * 0.34f; p.width = 0.38f; p.reverb_send = 0.30f; break;
        case 6:  /* PPath_Collect3_1 (very quiet raw RMS=314) */
            p.gain = 1.75f; p.pan = alt * 0.40f; p.width = 0.40f; p.reverb_send = 0.32f; break;
        case 15: /* Score1_2 */
            p.gain = 1.02f; p.pan = alt * 0.26f; p.width = 0.26f; p.reverb_send = 0.20f; break;
        case 1:  /* Die2_1 (very loud raw RMS=10640) */
            p.gain = 0.72f; p.pan = 0.00f;       p.width = 0.36f; p.reverb_send = 0.30f; break;
        case 20: /* Spawn2_1 (quiet raw RMS=592) */
            p.gain = 1.65f; p.pan = 0.00f;       p.width = 0.58f; p.reverb_send = 0.36f; break;
        case 5:  /* PPath_Comp1_3 */
        case 8:  /* Tunnel2_2 */
        case 14: /* Hyperspace2_2 */
        case 17: /* Extra_Life1_1 */
        case 18: /* Word_Complete1_1 */
        case 19: /* Level_Complete2_1 */
            p.gain = 1.04f; p.pan = 0.00f;       p.width = 0.70f; p.reverb_send = 0.44f; break;
        case 9:  /* Break_Wall3_2 */
        case 11: /* Solid_Wall4_2 */
            p.gain = 1.02f; p.pan = alt * 0.18f; p.width = 0.26f; p.reverb_send = 0.20f; break;
        case 10: /* Page_Change2_1 */
        case 13: /* Select2_1 */
            p.gain = 0.96f; p.pan = 0.00f;       p.width = 0.14f; p.reverb_send = 0.10f; break;
        case 2:  /* Invincible1_2 */
        case 3:  /* Take_Lead1_1 */
        case 4:  /* Time_Low1_2 */
        case 7:  /* Boost_Expired2_2 */
        case 12: /* Boost2_2 */
        case 16: /* Continue_Count1_1 */
        default:
            p.gain = 0.98f; p.pan = 0.00f;       p.width = 0.32f; p.reverb_send = 0.22f; break;
    }
    return p;
}

/* ================= Music Stem & Polyphonic SFX Voice State ================= */
#define STEM_DELAY_MAX 540
static const int kStemDelayLen[3] = { 283, 397, 521 }; /* mutually prime ~6..12 ms @ 44.1k */

typedef struct HqStemState {
    float hist[4];
    float dc_x1, dc_y1;
    float hp_side_x1, hp_side_y1; /* 260 Hz HPF on decorrelated side signal */
    float delay[STEM_DELAY_MAX];
    int   delay_idx;
    float lfo_phase;
    float sm_gain, sm_pan, sm_width, sm_rev;
    bool  has_profile;
    int   seam_rem;
    float seam_tail;
} HqStemState;

typedef struct HqSfxVoice {
    bool     active;
    bool     stopping;
    uint32_t sample_addr;
    int32_t  sfx_id;
    int32_t  pos_samples;
    int32_t  total_samples;
    uint8_t  loop_count;
    uint8_t  loops_left;
    int      fade_in_pos;
    int      fade_out_rem;
    uint64_t trigger_seq;
    float    hist[4];
    float    dc_x1, dc_y1;
    float    gainL, gainR;
    float    width;
    float    reverb_send;
} HqSfxVoice;

/* ================= Stereo Freeverb Room Reverb ================= */
#define NUM_COMBS    4
#define NUM_ALLPASS  2
#define MAX_COMB_LEN 1420
#define MAX_AP_LEN   600

static const int kCombLenL[NUM_COMBS]   = { 1116, 1188, 1277, 1356 };
static const int kCombLenR[NUM_COMBS]   = { 1139, 1211, 1300, 1379 };
static const int kAllpLenL[NUM_ALLPASS] = { 556, 441 };
static const int kAllpLenR[NUM_ALLPASS] = { 579, 464 };

typedef struct CombFilter {
    float buf[MAX_COMB_LEN];
    int   len;
    int   idx;
    float store;
} CombFilter;

typedef struct AllpassFilter {
    float buf[MAX_AP_LEN];
    int   len;
    int   idx;
} AllpassFilter;

typedef struct StereoReverb {
    CombFilter    combL[NUM_COMBS], combR[NUM_COMBS];
    AllpassFilter apL[NUM_ALLPASS], apR[NUM_ALLPASS];
    Biquad        hpL, hpR; /* 260 Hz HPF on reverb return so bass stays tight */
} StereoReverb;

static inline float comb_tick(CombFilter *c, float in, float feedback, float damp1, float damp2) {
    float out = c->buf[c->idx];
    c->store = flush_denorm(out * damp2 + c->store * damp1);
    c->buf[c->idx] = flush_denorm(in + c->store * feedback);
    if (++c->idx >= c->len) c->idx = 0;
    return out;
}

static inline float allpass_tick(AllpassFilter *a, float in) {
    float bufout = a->buf[a->idx];
    float out = -in + bufout;
    a->buf[a->idx] = flush_denorm(in + bufout * 0.5f);
    if (++a->idx >= a->len) a->idx = 0;
    return out;
}

/* ================= Static Engine State ================= */
static bool         s_inited = false;
static HqStemState  s_stems[3];
static HqSfxVoice   s_sfx[HQ_MAX_SFX];
static uint64_t     s_sfx_seq = 0;
static double       s_phase = 0.0;

/* Wide SFX bus decorrelator (short 7.5 ms micro-delay on wide SFX only) */
#define SFX_WIDE_DELAY 331
static float s_sfx_wide_buf[SFX_WIDE_DELAY];
static int   s_sfx_wide_idx = 0;
static float s_sfx_wide_hp_x1 = 0.0f, s_sfx_wide_hp_y1 = 0.0f;

/* Master 44.1 kHz stereo DSP buses */
static Biquad s_lpf1_L, s_lpf1_R;   /* 4th-order Butterworth stage 1 @ 3750 Hz */
static Biquad s_lpf2_L, s_lpf2_R;   /* 4th-order Butterworth stage 2 @ 3750 Hz */
static Biquad s_exc_hp_L, s_exc_hp_R;   /* Exciter input HPF @ 1850 Hz */
static Biquad s_exc_bp_hp_L, s_exc_bp_hp_R; /* Exciter output HPF @ 3850 Hz */
static Biquad s_exc_bp_lp_L, s_exc_bp_lp_R; /* Exciter output LPF @ 9200 Hz */
static Biquad s_bass_L, s_bass_R;   /* Warm bass low-shelf +2.2 dB @ 115 Hz */
static float  s_sub_mono_x1 = 0.0f, s_sub_mono_y1 = 0.0f; /* 140 Hz side HPF */
static StereoReverb s_reverb;
static float  s_out_dc_xL = 0.0f, s_out_dc_yL = 0.0f;
static float  s_out_dc_xR = 0.0f, s_out_dc_yR = 0.0f;
static float  s_lim_env = 0.0f;

/* Volume & mode state (persists across audio_hq_reset unless explicitly changed) */
static int   s_game_music_vol  = 6; /* Symbian default 6/8 */
static int   s_game_sfx_vol    = 8; /* Symbian default 8/8 */
static int   s_game_master_vol = 4; /* Symbian default 4/8 */
static float s_host_user_vol   = 1.0f;
static float s_host_duck_vol   = 1.0f;
static bool  s_reverb_enabled  = true;

static float s_cur_music_gain  = 0.75f;
static float s_cur_sfx_gain    = 1.00f;
static float s_cur_master_gain = 0.60f;
static float s_cur_rev_mix     = 1.00f;

/* Rendered output buffer consumed by thunk_audio_write() */
static int16_t s_rendered_pcm[AUDIO_HQ_MAX_FRAMES * AUDIO_HQ_CH];
static int     s_rendered_frames = 0;
static bool    s_has_rendered    = false;

/* Temporary per-chunk float work buffers (stack-safe static) */
static float s_dryL[AUDIO_HQ_MAX_FRAMES];
static float s_dryR[AUDIO_HQ_MAX_FRAMES];
static float s_revL[AUDIO_HQ_MAX_FRAMES];
static float s_revR[AUDIO_HQ_MAX_FRAMES];

/* Legacy mono fallback history */
static float  s_legacy_hist[4];
static double s_legacy_phase = 0.0;
static float  s_legacy_delay[400];
static int    s_legacy_delay_idx = 0;
static Biquad s_legacy_lpf1, s_legacy_lpf2;

static void init_dsp_filters(void) {
    const double fs = (double)AUDIO_HQ_RATE;

    /* 4th-order Butterworth anti-imaging LPF @ 3750 Hz (Q1=0.5411961, Q2=1.3065630) */
    biquad_set_lpf(&s_lpf1_L, 3750.0, 0.54119610, fs);
    biquad_set_lpf(&s_lpf1_R, 3750.0, 0.54119610, fs);
    biquad_set_lpf(&s_lpf2_L, 3750.0, 1.30656296, fs);
    biquad_set_lpf(&s_lpf2_R, 3750.0, 1.30656296, fs);

    /* Band-limited harmonic exciter filters */
    biquad_set_hpf(&s_exc_hp_L,    1600.0, 0.70710678, fs);
    biquad_set_hpf(&s_exc_hp_R,    1600.0, 0.70710678, fs);
    biquad_set_hpf(&s_exc_bp_hp_L, 3900.0, 0.70710678, fs);
    biquad_set_hpf(&s_exc_bp_hp_R, 3900.0, 0.70710678, fs);
    biquad_set_lpf(&s_exc_bp_lp_L, 9800.0, 0.70710678, fs);
    biquad_set_lpf(&s_exc_bp_lp_R, 9800.0, 0.70710678, fs);

    /* Warm bass low-shelf (+2.2 dB @ 115 Hz) */
    biquad_set_lowshelf(&s_bass_L, 115.0, 2.2, fs);
    biquad_set_lowshelf(&s_bass_R, 115.0, 2.2, fs);

    /* Reverb delay lengths & return HPF */
    for (int i = 0; i < NUM_COMBS; i++) {
        s_reverb.combL[i].len = kCombLenL[i];
        s_reverb.combR[i].len = kCombLenR[i];
    }
    for (int i = 0; i < NUM_ALLPASS; i++) {
        s_reverb.apL[i].len = kAllpLenL[i];
        s_reverb.apR[i].len = kAllpLenR[i];
    }
    biquad_set_hpf(&s_reverb.hpL, 260.0, 0.70710678, fs);
    biquad_set_hpf(&s_reverb.hpR, 260.0, 0.70710678, fs);

    /* Legacy mono fallback filters */
    biquad_set_lpf(&s_legacy_lpf1, 3700.0, 0.54119610, fs);
    biquad_set_lpf(&s_legacy_lpf2, 3700.0, 1.30656296, fs);
    s_inited = true;
}

static float compute_game_slider_gain(int vol_1_to_8, bool master_curve) {
    if (vol_1_to_8 <= 1) return 0.0f;
    if (vol_1_to_8 > 8)  vol_1_to_8 = 8;
    float norm = (float)vol_1_to_8 / 8.0f;
    /* Modern perceptual curve on master so Symbian's default 4/8 sounds full (~68%),
       while 8/8 runs cleanly through the linked soft-knee limiter with 0% clipping */
    return master_curve ? powf(norm, 0.55f) : norm;
}

/* ================= Public Control API ================= */
void audio_hq_reset(void) {
    memset(s_stems, 0, sizeof(s_stems));
    memset(s_sfx, 0, sizeof(s_sfx));
    memset(s_sfx_wide_buf, 0, sizeof(s_sfx_wide_buf));
    memset(&s_reverb, 0, sizeof(s_reverb));
    memset(s_legacy_hist, 0, sizeof(s_legacy_hist));
    memset(s_legacy_delay, 0, sizeof(s_legacy_delay));

    s_phase = 0.0;
    s_sfx_wide_idx = 0;
    s_sfx_wide_hp_x1 = 0.0f;
    s_sfx_wide_hp_y1 = 0.0f;
    s_sub_mono_x1 = 0.0f;
    s_sub_mono_y1 = 0.0f;
    s_out_dc_xL = s_out_dc_yL = 0.0f;
    s_out_dc_xR = s_out_dc_yR = 0.0f;
    s_lim_env = 0.0f;
    s_rendered_frames = 0;
    s_has_rendered = false;
    s_legacy_phase = 0.0;
    s_legacy_delay_idx = 0;

    biquad_reset(&s_lpf1_L); biquad_reset(&s_lpf1_R);
    biquad_reset(&s_lpf2_L); biquad_reset(&s_lpf2_R);
    biquad_reset(&s_exc_hp_L); biquad_reset(&s_exc_hp_R);
    biquad_reset(&s_exc_bp_hp_L); biquad_reset(&s_exc_bp_hp_R);
    biquad_reset(&s_exc_bp_lp_L); biquad_reset(&s_exc_bp_lp_R);
    biquad_reset(&s_bass_L); biquad_reset(&s_bass_R);
    biquad_reset(&s_legacy_lpf1); biquad_reset(&s_legacy_lpf2);

    init_dsp_filters();

    s_cur_music_gain  = compute_game_slider_gain(s_game_music_vol, false) * 1.45f;
    s_cur_sfx_gain    = compute_game_slider_gain(s_game_sfx_vol, false) * 1.55f;
    s_cur_master_gain = compute_game_slider_gain(s_game_master_vol, true) * s_host_user_vol * s_host_duck_vol;
    s_cur_rev_mix     = s_reverb_enabled ? 1.0f : 0.0f;
}

void audio_hq_set_game_volumes(int music_vol, int sfx_vol, int master_vol) {
    s_game_music_vol  = music_vol;
    s_game_sfx_vol    = sfx_vol;
    s_game_master_vol = master_vol;
}

void audio_hq_set_master_vol_only(int master_vol) {
    s_game_master_vol = master_vol;
}

void audio_hq_set_host_gain(float user_vol_0_to_1, float duck_0_to_1) {
    s_host_user_vol = clampf_hq(user_vol_0_to_1, 0.0f, 1.0f);
    s_host_duck_vol = clampf_hq(duck_0_to_1, 0.0f, 1.0f);
}

void audio_hq_set_reverb_enabled(bool enabled) {
    s_reverb_enabled = enabled;
}

void audio_hq_clear_groove_stems(void) {
    for (int c = 0; c < 3; c++) {
        memset(s_stems[c].hist, 0, sizeof(s_stems[c].hist));
        s_stems[c].has_profile = false;
        s_stems[c].seam_rem = 0;
        s_stems[c].seam_tail = 0.0f;
    }
}

/* ================= 12-Voice Polyphonic SFX Pool ================= */
void audio_hq_play_sfx(uint32_t sample_addr, int32_t sfx_id, uint8_t loops) {
    if (!sample_addr) return;
    CSample *s = GUEST_PTR(CSample, sample_addr);
    if (!s->iOrigPcmPtr || s->iAdpcmBytes <= 0) return;

    int slot = -1;

    /* For infinite-looping SFX (e.g. Time_Low, Invincible, Score loop), reuse existing voice */
    if (loops == 0xFFu) {
        for (int i = 0; i < HQ_MAX_SFX; i++) {
            if (s_sfx[i].active && !s_sfx[i].stopping &&
                s_sfx[i].sfx_id == sfx_id && s_sfx[i].loop_count == 0xFFu) {
                slot = i;
                break;
            }
        }
    }

    /* Otherwise pick a free voice */
    if (slot < 0) {
        for (int i = 0; i < HQ_MAX_SFX; i++) {
            if (!s_sfx[i].active) {
                slot = i;
                break;
            }
        }
    }

    /* Prefer stealing a stopping voice, then the oldest active non-looping voice */
    if (slot < 0) {
        uint64_t best_seq = UINT64_MAX;
        for (int i = 0; i < HQ_MAX_SFX; i++) {
            if (s_sfx[i].stopping) {
                slot = i;
                break;
            }
            if (s_sfx[i].loop_count != 0xFFu && s_sfx[i].trigger_seq < best_seq) {
                best_seq = s_sfx[i].trigger_seq;
                slot = i;
            }
        }
    }
    if (slot < 0) slot = 0;

    StemProfile prof = classify_sfx(sfx_id);
    float angle = (prof.pan + 1.0f) * (float)(HQ_PI * 0.25);

    HqSfxVoice *v = &s_sfx[slot];
    memset(v, 0, sizeof(*v));
    v->active        = true;
    v->stopping      = false;
    v->sample_addr   = sample_addr;
    v->sfx_id        = sfx_id;
    v->pos_samples   = 0;
    v->total_samples = s->iAdpcmBytes * 2;
    v->loop_count    = loops;
    v->loops_left    = (uint8_t)(loops - 1u);
    v->fade_in_pos   = 0;
    v->fade_out_rem  = 0;
    v->trigger_seq   = ++s_sfx_seq;
    v->gainL         = prof.gain * cosf(angle);
    v->gainR         = prof.gain * sinf(angle);
    v->width         = prof.width;
    v->reverb_send   = prof.reverb_send;
}

void audio_hq_stop_sfx_id(int32_t sfx_id) {
    for (int i = 0; i < HQ_MAX_SFX; i++) {
        if (s_sfx[i].active && !s_sfx[i].stopping && s_sfx[i].sfx_id == sfx_id) {
            s_sfx[i].stopping = true;
            s_sfx[i].fade_out_rem = HQ_SFX_FADEOUT;
        }
    }
}

void audio_hq_stop_all_sfx(void) {
    for (int i = 0; i < HQ_MAX_SFX; i++) {
        if (s_sfx[i].active && !s_sfx[i].stopping) {
            s_sfx[i].stopping = true;
            s_sfx[i].fade_out_rem = HQ_SFX_FADEOUT;
        }
    }
}

bool audio_hq_is_sfx_playing(int32_t sfx_id) {
    for (int i = 0; i < HQ_MAX_SFX; i++) {
        if (s_sfx[i].active && !s_sfx[i].stopping && s_sfx[i].sfx_id == sfx_id) {
            return true;
        }
    }
    return false;
}

static float sfx_voice_next_sample(HqSfxVoice *v) {
    if (!v->active || !v->sample_addr) return 0.0f;
    CSample *s = GUEST_PTR(CSample, v->sample_addr);
    if (!s->iOrigPcmPtr || v->total_samples <= 0) {
        v->active = false;
        return 0.0f;
    }

    if (v->pos_samples >= v->total_samples) {
        if (!v->stopping && (v->loop_count == 0xFFu || (v->loop_count > 0 && v->loops_left > 0))) {
            v->pos_samples = 0;
            if (v->loop_count != 0xFFu) v->loops_left--;
        } else {
            v->active = false;
            return 0.0f;
        }
    }

    const int16_t *pcm = GUEST_PTR(const int16_t, s->iOrigPcmPtr);
    float raw = (float)pcm[v->pos_samples++] * (1.0f / 32768.0f);

    /* Per-voice gentle DC removal */
    float x = raw - v->dc_x1 + 0.992f * v->dc_y1;
    v->dc_x1 = raw;
    v->dc_y1 = flush_denorm(x);

    /* Soft fade-in on voice start (eliminates ADPCM step-0 click) */
    if (v->fade_in_pos < HQ_SFX_FADEIN) {
        x *= (float)v->fade_in_pos / (float)HQ_SFX_FADEIN;
        v->fade_in_pos++;
    }

    /* Soft fade-out on natural end (non-looping) or explicit stop */
    if (v->stopping) {
        if (v->fade_out_rem <= 0) {
            v->active = false;
            return 0.0f;
        }
        x *= (float)v->fade_out_rem / (float)HQ_SFX_FADEOUT;
        v->fade_out_rem--;
        if (v->fade_out_rem <= 0) {
            v->active = false;
        }
    } else if (v->loop_count != 0xFFu && v->loops_left == 0) {
        int rem = v->total_samples - v->pos_samples;
        if (rem < HQ_SFX_FADEOUT) {
            x *= (float)rem / (float)HQ_SFX_FADEOUT;
        }
    }
    return x;
}

/* ================= Master 44.1 kHz Stereo Bus Processor ================= */
static void process_master_bus(int out_frames, int16_t *out_stereo) {
    const float target_master = compute_game_slider_gain(s_game_master_vol, true)
                              * s_host_user_vol * s_host_duck_vol;
    const float target_rev    = s_reverb_enabled ? 1.0f : 0.0f;

    /* ~15 ms smoothing coefficient @ 44.1 kHz */
    const float gain_smooth = 0.0015f;
    /* Limiter attack ~0.5 ms, release ~65 ms @ 44.1 kHz */
    const float lim_att = 1.0f - expf(-1.0f / (0.0005f * (float)AUDIO_HQ_RATE));
    const float lim_rel = 1.0f - expf(-1.0f / (0.0650f * (float)AUDIO_HQ_RATE));
    /* 1-pole HPF at 140 Hz for sub-bass mono anchoring of the stereo Side signal */
    const float side_hp_a = expf((float)(-2.0 * HQ_PI * 140.0 / (double)AUDIO_HQ_RATE));

    for (int f = 0; f < out_frames; f++) {
        s_cur_master_gain += (target_master - s_cur_master_gain) * gain_smooth;
        s_cur_rev_mix     += (target_rev    - s_cur_rev_mix)     * gain_smooth;

        /* 1. 4th-order Butterworth anti-imaging LPF @ 3750 Hz (eliminates 8 kHz mirror buzz) */
        float dL = biquad_tick(&s_lpf2_L, biquad_tick(&s_lpf1_L, s_dryL[f]));
        float dR = biquad_tick(&s_lpf2_R, biquad_tick(&s_lpf1_R, s_dryR[f]));

        /* 2. Band-limited psychoacoustic harmonic exciter (synthesizes airy 4-9.8 kHz shimmer) */
        float exInL = biquad_tick(&s_exc_hp_L, dL);
        float exInR = biquad_tick(&s_exc_hp_R, dR);
        float drvL  = tanhf(exInL * 14.0f);
        float drvR  = tanhf(exInR * 14.0f);
        float exSatL = drvL + 0.45f * (drvL * drvL);
        float exSatR = drvR + 0.45f * (drvR * drvR);
        float excL = biquad_tick(&s_exc_bp_lp_L, biquad_tick(&s_exc_bp_hp_L, exSatL));
        float excR = biquad_tick(&s_exc_bp_lp_R, biquad_tick(&s_exc_bp_hp_R, exSatR));

        dL += excL * 0.075f;
        dR += excR * 0.075f;

        /* 3. Warm bass low-shelf (+2.2 dB @ 115 Hz) */
        dL = biquad_tick(&s_bass_L, dL);
        dR = biquad_tick(&s_bass_R, dR);

        /* 4. Sub-bass mono anchor (keep <140 Hz centered & punchy on headphones/speakers) */
        float mid  = 0.5f * (dL + dR);
        float side = 0.5f * (dL - dR);
        float side_hp = side_hp_a * (s_sub_mono_y1 + side - s_sub_mono_x1);
        s_sub_mono_x1 = side;
        s_sub_mono_y1 = flush_denorm(side_hp);
        dL = mid + side_hp;
        dR = mid - side_hp;

        /* 5. Stereo cyber-arcade room reverb (always ticked gently while tail decays or enabled) */
        if (s_cur_rev_mix > 0.0005f) {
            float rInL = s_revL[f] * 0.72f + s_revR[f] * 0.28f;
            float rInR = s_revR[f] * 0.72f + s_revL[f] * 0.28f;
            float accL = 0.0f, accR = 0.0f;
            for (int ci = 0; ci < NUM_COMBS; ci++) {
                accL += comb_tick(&s_reverb.combL[ci], rInL, 0.81f, 0.34f, 0.66f);
                accR += comb_tick(&s_reverb.combR[ci], rInR, 0.81f, 0.34f, 0.66f);
            }
            for (int ai = 0; ai < NUM_ALLPASS; ai++) {
                accL = allpass_tick(&s_reverb.apL[ai], accL);
                accR = allpass_tick(&s_reverb.apR[ai], accR);
            }
            float wL = biquad_tick(&s_reverb.hpL, accL * 0.36f);
            float wR = biquad_tick(&s_reverb.hpR, accR * 0.36f);
            dL += wL * s_cur_rev_mix;
            dR += wR * s_cur_rev_mix;
        }

        /* 6. Output DC blocker (20 Hz) */
        float yL = dL - s_out_dc_xL + 0.997f * s_out_dc_yL;
        s_out_dc_xL = dL;
        s_out_dc_yL = flush_denorm(yL);
        float yR = dR - s_out_dc_xR + 0.997f * s_out_dc_yR;
        s_out_dc_xR = dR;
        s_out_dc_yR = flush_denorm(yR);

        /* 7. Apply smooth master/host/duck volume */
        yL *= s_cur_master_gain;
        yR *= s_cur_master_gain;

        /* 8. Linked stereo transparent soft-knee peak limiter (ceiling -0.2 dBFS, 0% hard clip) */
        float pk = fmaxf(fabsf(yL), fabsf(yR));
        if (pk > s_lim_env) {
            s_lim_env += (pk - s_lim_env) * lim_att;
        } else {
            s_lim_env += (pk - s_lim_env) * lim_rel;
        }
        s_lim_env = flush_denorm(s_lim_env);

        const float thresh = 0.85f;
        float lim_gain = 1.0f;
        if (s_lim_env > thresh) {
            float excess = s_lim_env - thresh;
            float compressed = thresh + (0.13f * excess) / (0.13f + excess);
            lim_gain = compressed / s_lim_env;
        }
        yL *= lim_gain;
        yR *= lim_gain;

        /* Final gentle safety tanh only if an extreme transient somehow exceeded 0.96 */
        if (fabsf(yL) > 0.96f) yL = tanhf(yL);
        if (fabsf(yR) > 0.96f) yR = tanhf(yR);

        /* Convert to S16 with subtle TPDF dither */
        float dither = next_tpdf_lsb();
        out_stereo[f * 2 + 0] = clamp_s16(yL * 32767.0f + dither);
        out_stereo[f * 2 + 1] = clamp_s16(yR * 32767.0f - dither);
    }
}

/* ================= Multi-Stem Render Entry Point ================= */
void audio_hq_mix_multistem_frame(const int16_t *stem_pcm[3],
                                  const int16_t  stem_prev_tail[3],
                                  const char    *stem_name[3],
                                  const int      seam_pos[3],
                                  int            num_in_samples,
                                  int            in_rate) {
    if (!s_inited) audio_hq_reset();
    if (num_in_samples <= 0 || in_rate <= 0) {
        s_rendered_frames = 0;
        s_has_rendered = false;
        return;
    }

    const double step = (double)in_rate / (double)AUDIO_HQ_RATE;
    const float target_mus = compute_game_slider_gain(s_game_music_vol, false) * 1.45f;
    const float target_sfx = compute_game_slider_gain(s_game_sfx_vol,   false) * 1.55f;

    /* Classify target stereo profile for each of the 3 Groove music stems */
    StemProfile prof[3];
    for (int c = 0; c < 3; c++) {
        prof[c] = classify_music_stem(stem_name[c]);
        if (!s_stems[c].has_profile && stem_name[c] && stem_name[c][0]) {
            s_stems[c].sm_gain  = prof[c].gain;
            s_stems[c].sm_pan   = prof[c].pan;
            s_stems[c].sm_width = prof[c].width;
            s_stems[c].sm_rev   = prof[c].reverb_send;
            s_stems[c].has_profile = true;
        }
    }

    /* 1-pole HPF at 260 Hz for stereo decorrelation side signals */
    const float w_hp_a = expf((float)(-2.0 * HQ_PI * 260.0 / (double)AUDIO_HQ_RATE));
    const float param_smooth = 0.0008f;

    int out_frames = 0;

    for (int i = 0; i < num_in_samples; i++) {
        /* Advance 3 music stem 4-point histories with seam de-clicking & DC removal */
        for (int c = 0; c < 3; c++) {
            HqStemState *st = &s_stems[c];
            float raw = 0.0f;
            if (stem_pcm[c]) {
                raw = (float)stem_pcm[c][i] * (1.0f / 32768.0f);
                /* Trigger or continue 3 ms micro-crossfade across any groovelet/loop seam */
                if (seam_pos[c] >= 0 && i == seam_pos[c]) {
                    st->seam_rem  = HQ_SEAM_XFADE;
                    st->seam_tail = (float)stem_prev_tail[c] * (1.0f / 32768.0f);
                }
                if (st->seam_rem > 0) {
                    float t = (float)(HQ_SEAM_XFADE - st->seam_rem) / (float)HQ_SEAM_XFADE;
                    raw = st->seam_tail * (1.0f - t) + raw * t;
                    st->seam_rem--;
                }
            } else {
                st->seam_rem = 0;
            }
            float x = raw - st->dc_x1 + 0.992f * st->dc_y1;
            st->dc_x1 = raw;
            st->dc_y1 = flush_denorm(x);

            st->hist[0] = st->hist[1];
            st->hist[1] = st->hist[2];
            st->hist[2] = st->hist[3];
            st->hist[3] = x;
        }

        /* Advance active polyphonic SFX 4-point histories */
        for (int v = 0; v < HQ_MAX_SFX; v++) {
            if (!s_sfx[v].active) continue;
            float x = sfx_voice_next_sample(&s_sfx[v]);
            s_sfx[v].hist[0] = s_sfx[v].hist[1];
            s_sfx[v].hist[1] = s_sfx[v].hist[2];
            s_sfx[v].hist[2] = s_sfx[v].hist[3];
            s_sfx[v].hist[3] = x;
        }

        while (s_phase < 1.0 && out_frames < AUDIO_HQ_MAX_FRAMES) {
            float t = (float)s_phase;
            s_cur_music_gain += (target_mus - s_cur_music_gain) * 0.002f;
            s_cur_sfx_gain   += (target_sfx - s_cur_sfx_gain)   * 0.002f;

            float dryL = 0.0f, dryR = 0.0f;
            float revL = 0.0f, revR = 0.0f;

            /* Mix 3 Groove music stems with individual stereo staging */
            for (int c = 0; c < 3; c++) {
                HqStemState *st = &s_stems[c];
                st->sm_gain  += (prof[c].gain        - st->sm_gain)  * param_smooth;
                st->sm_pan   += (prof[c].pan         - st->sm_pan)   * param_smooth;
                st->sm_width += (prof[c].width       - st->sm_width) * param_smooth;
                st->sm_rev   += (prof[c].reverb_send - st->sm_rev)   * param_smooth;

                float smp = catmull_rom(st->hist[0], st->hist[1], st->hist[2], st->hist[3], t);
                smp *= (st->sm_gain * s_cur_music_gain);

                float pan = st->sm_pan;
                if (prof[c].lfo_rate > 0.0f) {
                    st->lfo_phase += (float)(2.0 * HQ_PI * (double)prof[c].lfo_rate / (double)AUDIO_HQ_RATE);
                    if (st->lfo_phase > (float)(2.0 * HQ_PI)) st->lfo_phase -= (float)(2.0 * HQ_PI);
                    pan = clampf_hq(pan + sinf(st->lfo_phase) * prof[c].lfo_depth, -0.75f, 0.75f);
                }

                float angle = (pan + 1.0f) * (float)(HQ_PI * 0.25);
                float cL = smp * cosf(angle);
                float cR = smp * sinf(angle);

                /* Band-limited (>260 Hz) stereo micro-decorrelator for wide ambient/melody stems */
                int dlen = kStemDelayLen[c];
                float delayed = st->delay[st->delay_idx];
                st->delay[st->delay_idx] = smp;
                if (++st->delay_idx >= dlen) st->delay_idx = 0;

                float diff = smp - delayed;
                float diff_hp = w_hp_a * (st->hp_side_y1 + diff - st->hp_side_x1);
                st->hp_side_x1 = diff;
                st->hp_side_y1 = flush_denorm(diff_hp);

                float side = diff_hp * (st->sm_width * 0.42f);
                float sL = cL + side;
                float sR = cR - side;

                dryL += sL;
                dryR += sR;
                revL += sL * st->sm_rev;
                revR += sR * st->sm_rev;
            }

            /* Mix all active polyphonic SFX voices */
            float wide_sfx_sum = 0.0f;
            for (int v = 0; v < HQ_MAX_SFX; v++) {
                if (!s_sfx[v].active) continue;
                float smp = catmull_rom(s_sfx[v].hist[0], s_sfx[v].hist[1],
                                        s_sfx[v].hist[2], s_sfx[v].hist[3], t);
                smp *= s_cur_sfx_gain;

                float sL = smp * s_sfx[v].gainL;
                float sR = smp * s_sfx[v].gainR;
                dryL += sL;
                dryR += sR;
                revL += sL * s_sfx[v].reverb_send;
                revR += sR * s_sfx[v].reverb_send;
                if (s_sfx[v].width > 0.22f) {
                    wide_sfx_sum += smp * (s_sfx[v].width * 0.36f);
                }
            }

            /* Apply shared band-limited stereo shimmer to wide dramatic SFX (Hyperspace, Level Complete, etc.) */
            float sfx_del = s_sfx_wide_buf[s_sfx_wide_idx];
            s_sfx_wide_buf[s_sfx_wide_idx] = wide_sfx_sum;
            if (++s_sfx_wide_idx >= SFX_WIDE_DELAY) s_sfx_wide_idx = 0;
            float sfx_diff = wide_sfx_sum - sfx_del;
            float sfx_hp = w_hp_a * (s_sfx_wide_hp_y1 + sfx_diff - s_sfx_wide_hp_x1);
            s_sfx_wide_hp_x1 = sfx_diff;
            s_sfx_wide_hp_y1 = flush_denorm(sfx_hp);
            dryL += sfx_hp;
            dryR -= sfx_hp;

            s_dryL[out_frames] = dryL;
            s_dryR[out_frames] = dryR;
            s_revL[out_frames] = revL;
            s_revR[out_frames] = revR;
            out_frames++;
            s_phase += step;
        }
        s_phase -= 1.0;
    }

    process_master_bus(out_frames, s_rendered_pcm);
    s_rendered_frames = out_frames;
    s_has_rendered = (out_frames > 0);
}

bool audio_hq_consume_rendered(const int16_t **out_stereo, int *out_frames) {
    if (!s_has_rendered || s_rendered_frames <= 0) return false;
    if (out_stereo) *out_stereo = s_rendered_pcm;
    if (out_frames) *out_frames = s_rendered_frames;
    s_has_rendered = false;
    return true;
}

/* ================= Fallback Mono Upsampler ================= */
int audio_hq_process(const int16_t *in_samples, int in_count, int in_rate,
                     int16_t *out_stereo, int max_out_frames) {
    if (in_count <= 0 || in_rate <= 0 || max_out_frames <= 0) return 0;
    if (!s_inited) audio_hq_reset();

    const double step = (double)in_rate / (double)AUDIO_HQ_RATE;
    const float host_gain = s_host_user_vol * s_host_duck_vol;
    int out_frames = 0;

    for (int i = 0; i < in_count; i++) {
        s_legacy_hist[0] = s_legacy_hist[1];
        s_legacy_hist[1] = s_legacy_hist[2];
        s_legacy_hist[2] = s_legacy_hist[3];
        s_legacy_hist[3] = (float)in_samples[i];

        while (s_legacy_phase < 1.0 && out_frames < max_out_frames) {
            float x = catmull_rom(s_legacy_hist[0], s_legacy_hist[1],
                                  s_legacy_hist[2], s_legacy_hist[3], (float)s_legacy_phase);
            float y = biquad_tick(&s_legacy_lpf2, biquad_tick(&s_legacy_lpf1, x));

            float delayed = s_legacy_delay[s_legacy_delay_idx];
            s_legacy_delay[s_legacy_delay_idx] = y;
            s_legacy_delay_idx = (s_legacy_delay_idx + 1) % 400;

            float side = (y - delayed) * 0.14f;
            out_stereo[out_frames * 2 + 0] = clamp_s16((y + side) * host_gain);
            out_stereo[out_frames * 2 + 1] = clamp_s16((y - side) * host_gain);
            out_frames++;
            s_legacy_phase += step;
        }
        s_legacy_phase -= 1.0;
    }
    return out_frames;
}
