/*
 * Original Ha-Dou proof-of-concept implementation.
 *
 * Public parameter names and value sets follow the reference hardware's
 * documentation. The 60-frame dry-relative latency base delay, modulation
 * structure, and filter topology are original design choices guided by
 * the documented behavior ("wave-like sound" = modulated delay/reverb).
 * Behavior not established by measurement is labeled in source and docs.
 */

#include "ha_dou.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "esspee_dsp.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define HADOU_SMOOTH_TIME_SECONDS 0.010f
#define HADOU_DENORMAL_FLOOR 1.0e-20f
#define HADOU_BASE_DELAY_48K 60      /* measured dry-relative latency */
#define HADOU_MAX_PRE_DELAY_MS 100.0f
#define HADOU_MOD_RATE_HZ 2.0f     /* measured from sustained-tone freq deviation */

/* Documented LOW CUT frequencies (Hz). Index 0 = FLAT (no high-pass). */
const float HADOU_LOW_CUT_FREQS[HADOU_LOW_CUT_COUNT] = {
    0, 20, 25, 31, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800
};
const char *const HADOU_LOW_CUT_LABELS[HADOU_LOW_CUT_COUNT] = {
    "FLAT", "20", "25", "31", "40", "50", "63", "80", "100", "125",
    "160", "200", "250", "315", "400", "500", "630", "800"
};

/* Documented HIGH CUT frequencies (Hz). Index 14 = FLAT (no low-pass). */
const float HADOU_HIGH_CUT_FREQS[HADOU_HIGH_CUT_COUNT] = {
    630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 0
};
const char *const HADOU_HIGH_CUT_LABELS[HADOU_HIGH_CUT_COUNT] = {
    "630", "800", "1000", "1250", "1600", "2000", "2500", "3150", "4000",
    "5000", "6300", "8000", "10000", "12500", "FLAT"
};

static int clamp_raw(int value, int lo, int hi)
{
    if (value < lo) return lo;
    if (value > hi) return hi;
    return value;
}

static int parse_raw(const char *text, int *value)
{
    char *end;
    long parsed;
    if (!text || !value || *text == '\0') return -1;
    parsed = strtol(text, &end, 10);
    if (end == text || *end != '\0') return -1;
    *value = (int)parsed;
    return 0;
}

/* The Move sends displayed enum labels. Numeric filter labels must not be
 * mistaken for raw parameter values: LOW CUT "20" means index 1, not raw 20;
 * HIGH CUT "630" means index 0, not a value to clamp to 127. */
static int parse_cut_index(const char *value, const char *const *labels,
                           int count, int *index)
{
    char *end;
    long parsed;
    if (!value || !labels || !index) return -1;
    for (int i = 0; i < count; ++i) {
        if (strcmp(value, labels[i]) == 0) {
            *index = i;
            return 0;
        }
    }
    parsed = strtol(value, &end, 10);
    if (end != value && *end == '\0' && parsed >= 0 && parsed < count) {
        *index = (int)parsed;
        return 0;
    }
    return -1;
}

static float zap_denormal(float value)
{
    if (!isfinite(value) || (value > -HADOU_DENORMAL_FLOOR &&
                             value < HADOU_DENORMAL_FLOOR)) return 0.0f;
    return value;
}

static float clamp_unit(float value)
{
    if (!isfinite(value)) return 0.0f;
    if (value > 1.0f) return 1.0f;
    if (value < -1.0f) return -1.0f;
    return value;
}

/* Map raw 0..127 to documented 0..100 (proportional). */
static float raw_to_percent(int raw)
{
    return (float)clamp_raw(raw, 0, 127) * (100.0f / 127.0f);
}

/* One-pole high-pass for the LOW CUT filter.
 * Topology confirmed by hot-noise measurement: LOW CUT=100 Hz fits a
 * one-pole HP within 0.2 dB (20 Hz: measured -14.2, predicted -14.1). */
static float highpass_one_pole(float input, float *state, float alpha)
{
    *state = zap_denormal(*state + alpha * (input - *state));
    return input - *state;
}

/* One-pole low-pass for the HIGH CUT filter. */
static float lowpass_one_pole(float input, float *state, float alpha)
{
    *state = zap_denormal(*state + alpha * (input - *state));
    return *state;
}

/* Compute one-pole coefficient from cutoff frequency. */
static float coeff_from_freq(float freq, int sample_rate)
{
    if (freq <= 0.0f) return 1.0f;
    float rc = 1.0f / (2.0f * (float)M_PI * freq);
    return 1.0f - expf(-1.0f / (rc * (float)sample_rate));
}

static int wrap_read_index(int write_index, int delay, int buffer_frames)
{
    int index = write_index - delay;
    if (index < 0) index += buffer_frames;
    return index;
}

/* Fractional delay read with linear interpolation. */
static float read_fractional(const float *buffer, int write_index,
                             float delay_frames, int buffer_frames)
{
    int delay_int = (int)delay_frames;
    float frac = delay_frames - (float)delay_int;
    int i0 = wrap_read_index(write_index, delay_int, buffer_frames);
    int i1 = wrap_read_index(write_index, delay_int + 1, buffer_frames);
    return buffer[i0] + (buffer[i1] - buffer[i0]) * frac;
}

static void update_targets(hadou_state_t *state)
{
    /* Pre-delay: 0..100 msec mapped from raw 0..127 (documented range).
     * Measurement attempt with white-noise cross-correlation was inconclusive
     * because the dry signal dominates the output, preventing isolation of
     * the wet-path delay. The linear 0-100 ms mapping follows the hardware
     * documentation. */
    float pre_ms = raw_to_percent(state->params.pre_delay);
    state->pre_delay_frames_target = (int)(pre_ms * 0.001f *
        (float)state->sample_rate + 0.5f);

    /* Modulation depth: controls amplitude modulation depth of the wet path.
     * Measurement shows no time-varying delay (cross-correlation std < 0.01
     * frames). MOD DEPTH modulates wet gain via LFO, with 90-degree L/R
     * phase offset producing stereo decorrelation.
     * The depth parameter is stored as frames for historical reasons; the
     * process function normalizes it to 0..1 for the AM depth. */
    float depth_pct = raw_to_percent(state->params.mod_depth) / 100.0f;
    float base_frames = (float)HADOU_BASE_DELAY_48K *
        ((float)state->sample_rate / (float)HADOU_MEASURED_SAMPLE_RATE);
    state->mod_depth_frames_target = depth_pct * base_frames * 0.25f;

    /* Feedback / decay time: measured from sustain-tone peak gain.
     * Feedback rises smoothly from 0 at TIME=0 to ~0.75 at TIME=127.
     * Fit: fb = 1.029*x - 0.286*x^2 (x = TIME/127, constrained fb=0 at x=0).
     * Wet gain at LEVEL=127 is 1.24x (+1.9 dB) measured from the TIME=0
     * baseline gain of +7.0 dB over dry. */
    float time_pct = raw_to_percent(state->params.time) / 100.0f;
    state->feedback_gain_target = 1.029f * time_pct - 0.286f * time_pct * time_pct;
    if (state->feedback_gain_target < 0.0f)
        state->feedback_gain_target = 0.0f;

    /* Wet level: measured wet_gain at LEVEL=127 is 1.24x.
     * Map 0..100% linearly to 0..1.24x. */
    float level_pct = raw_to_percent(state->params.level) / 100.0f;
    state->wet_gain_target = level_pct * 1.24f;
}

int hadou_init(hadou_state_t *state, int sample_rate)
{
    if (!state || (sample_rate != 44100 && sample_rate != 48000)) return -1;
    memset(state, 0, sizeof(*state));
    state->sample_rate = sample_rate;
    state->denormal_floor = HADOU_DENORMAL_FLOOR;
    state->smooth_coefficient = 1.0f /
        (HADOU_SMOOTH_TIME_SECONDS * (float)sample_rate);
    state->mod_rate_hz = HADOU_MOD_RATE_HZ;

    /* Buffer must hold base delay + max pre-delay + max modulation depth +
     * feedback tail + margin. Worst case ~200 ms at 48 kHz = 9600 frames. */
    state->delay_buffer_frames = sample_rate / 2 + 1024;
    state->delay_l = (float *)calloc((size_t)state->delay_buffer_frames,
                                     sizeof(float));
    state->delay_r = (float *)calloc((size_t)state->delay_buffer_frames,
                                     sizeof(float));
    if (!state->delay_l || !state->delay_r) {
        hadou_destroy(state);
        return -1;
    }

    state->params.mod_depth = 64;
    state->params.time = 50;
    state->params.level = 100;
    state->params.low_cut = 0;
    state->params.high_cut = 14;  /* FLAT */
    state->params.pre_delay = 0;
    update_targets(state);
    state->pre_delay_frames = state->pre_delay_frames_target;
    state->mod_depth_frames = state->mod_depth_frames_target;
    state->feedback_gain = state->feedback_gain_target;
    state->wet_gain = state->wet_gain_target;
    return 0;
}

void hadou_destroy(hadou_state_t *state)
{
    if (!state) return;
    free(state->delay_l);
    free(state->delay_r);
    state->delay_l = NULL;
    state->delay_r = NULL;
}

int hadou_set_param(hadou_state_t *state, const char *key, const char *value)
{
    int raw;
    int *target = NULL;
    if (!state || !key || !value) return -1;
    if (strcmp(key, "hadou_mod_depth") == 0) {
        if (parse_raw(value, &raw) != 0) return -1;
        target = &state->params.mod_depth;
    } else if (strcmp(key, "hadou_time") == 0) {
        if (parse_raw(value, &raw) != 0) return -1;
        target = &state->params.time;
    } else if (strcmp(key, "hadou_level") == 0) {
        if (parse_raw(value, &raw) != 0) return -1;
        target = &state->params.level;
    } else if (strcmp(key, "hadou_low_cut") == 0) {
        if (parse_cut_index(value, HADOU_LOW_CUT_LABELS,
                            HADOU_LOW_CUT_COUNT, &raw) != 0) return -1;
        target = &state->params.low_cut;
    } else if (strcmp(key, "hadou_high_cut") == 0) {
        if (parse_cut_index(value, HADOU_HIGH_CUT_LABELS,
                            HADOU_HIGH_CUT_COUNT, &raw) != 0) return -1;
        target = &state->params.high_cut;
    } else if (strcmp(key, "hadou_pre_delay") == 0) {
        if (parse_raw(value, &raw) != 0) return -1;
        target = &state->params.pre_delay;
    } else {
        return -1;
    }
    *target = clamp_raw(raw, 0, 127);
    update_targets(state);
    return 0;
}

int hadou_get_raw(const hadou_state_t *state, const char *key, int *value)
{
    if (!state || !key || !value) return -1;
    if (strcmp(key, "hadou_mod_depth") == 0) *value = state->params.mod_depth;
    else if (strcmp(key, "hadou_time") == 0) *value = state->params.time;
    else if (strcmp(key, "hadou_level") == 0) *value = state->params.level;
    else if (strcmp(key, "hadou_low_cut") == 0) *value = state->params.low_cut;
    else if (strcmp(key, "hadou_high_cut") == 0) *value = state->params.high_cut;
    else if (strcmp(key, "hadou_pre_delay") == 0) *value = state->params.pre_delay;
    else return -1;
    return 0;
}

void hadou_process(hadou_state_t *state, int16_t *audio, int frames)
{
    if (!state || !state->delay_l || !state->delay_r || !audio || frames <= 0)
        return;

    float rate_scale = (float)state->sample_rate / (float)HADOU_MEASURED_SAMPLE_RATE;
    int base_delay = (int)((float)HADOU_BASE_DELAY_48K * rate_scale + 0.5f);

    float hp_alpha = coeff_from_freq(
        HADOU_LOW_CUT_FREQS[clamp_raw(state->params.low_cut, 0, HADOU_LOW_CUT_COUNT - 1)],
        state->sample_rate);
    float lp_alpha = coeff_from_freq(
        HADOU_HIGH_CUT_FREQS[clamp_raw(state->params.high_cut, 0, HADOU_HIGH_CUT_COUNT - 1)],
        state->sample_rate);

    for (int frame = 0; frame < frames; ++frame) {
        float input_l = esspee_i16_to_float(audio[frame * 2]);
        float input_r = esspee_i16_to_float(audio[frame * 2 + 1]);

        /* Smooth parameter targets. */
        state->wet_gain = zap_denormal(state->wet_gain +
            (state->wet_gain_target - state->wet_gain) * state->smooth_coefficient);
        state->feedback_gain = zap_denormal(state->feedback_gain +
            (state->feedback_gain_target - state->feedback_gain) *
            state->smooth_coefficient);
        state->mod_depth_frames = zap_denormal(state->mod_depth_frames +
            (state->mod_depth_frames_target - state->mod_depth_frames) *
            state->smooth_coefficient);

        /* Advance pre-delay target (integer, no interpolation needed). */
        if (state->pre_delay_frames < state->pre_delay_frames_target)
            ++state->pre_delay_frames;
        else if (state->pre_delay_frames > state->pre_delay_frames_target)
            --state->pre_delay_frames;

        /* LFO: amplitude/phase modulation of the wet path.
         * Measurement shows no detectable time-varying delay via
         * cross-correlation (std < 0.01 frames). The "wave-like" texture
         * comes from modulating the wet gain/phase, not the delay time.
         * Stereo phase offset between L and R produces the measured
         * stereo decorrelation as MOD DEPTH increases. */
        state->mod_phase += 2.0f * (float)M_PI * state->mod_rate_hz /
                           (float)state->sample_rate;
        if (state->mod_phase > 2.0f * (float)M_PI)
            state->mod_phase -= 2.0f * (float)M_PI;
        float mod_l = sinf(state->mod_phase);
        float mod_r = sinf(state->mod_phase + ((float)M_PI * 0.5f));

        /* Read the delayed signal: pre-delay + base delay (no modulation). */
        float total_delay_l = (float)(state->pre_delay_frames + base_delay);
        float total_delay_r = (float)(state->pre_delay_frames + base_delay);

        float delayed_l = read_fractional(state->delay_l, state->write_index,
                                          total_delay_l, state->delay_buffer_frames);
        float delayed_r = read_fractional(state->delay_r, state->write_index,
                                          total_delay_r, state->delay_buffer_frames);

        /* Apply filters to the delayed (wet) signal. */
        float wet_l = highpass_one_pole(delayed_l, &state->hp_l, hp_alpha);
        float wet_r = highpass_one_pole(delayed_r, &state->hp_r, hp_alpha);
        wet_l = lowpass_one_pole(wet_l, &state->lp_l, lp_alpha);
        wet_r = lowpass_one_pole(wet_r, &state->lp_r, lp_alpha);

        /* Apply LFO amplitude modulation to the wet signal.
         * The modulation depth controls the AM depth: at depth=0, no
         * modulation; at depth=max, ~6.6% AM (measured from envelope
         * spectrum of sustain tone at MOD DEPTH=127, 2 Hz component
         * 5.6 dB above noise floor).
         * The stereo phase offset creates the decorrelation. */
        float depth_factor = state->mod_depth_frames /
            ((float)HADOU_BASE_DELAY_48K * 0.25f *
             ((float)state->sample_rate / (float)HADOU_MEASURED_SAMPLE_RATE) + 1e-20f);
        depth_factor = depth_factor > 1.0f ? 1.0f : depth_factor;
        float am_l = 1.0f + depth_factor * 0.066f * mod_l;
        float am_r = 1.0f + depth_factor * 0.066f * mod_r;
        wet_l *= am_l;
        wet_r *= am_r;

        /* Write input + feedback into the delay buffer. */
        float write_l = zap_denormal(clamp_unit(
            input_l + wet_l * state->feedback_gain));
        float write_r = zap_denormal(clamp_unit(
            input_r + wet_r * state->feedback_gain));
        state->delay_l[state->write_index] = write_l;
        state->delay_r[state->write_index] = write_r;

        /* Output: dry + wet * level. */
        float output_l = input_l + wet_l * state->wet_gain;
        float output_r = input_r + wet_r * state->wet_gain;
        audio[frame * 2] = esspee_float_to_i16(output_l);
        audio[frame * 2 + 1] = esspee_float_to_i16(output_r);

        if (++state->write_index >= state->delay_buffer_frames)
            state->write_index = 0;
    }
}
