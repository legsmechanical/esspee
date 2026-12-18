/*
 * Original Ko-Da-Ma proof-of-concept implementation.
 *
 * Exact delay selections and the mode boundary come from sanitized spec
 * KDM-POC-MEASURED-001. The feedback curve, damping filter topology,
 * smoothing times, wet scale, and extrapolation of PAN timing beyond the
 * measured TIME=0 combination are original conservative design choices.
 */

#include "ko_da_ma.h"

#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "esspee_dsp.h"

#define KDM_DELAY_FADE_SECONDS 0.020f
#define KDM_SMOOTH_TIME_SECONDS 0.010f
#define KDM_DAMP_REFERENCE_RETAIN 0.95f
#define KDM_SEND_REFERENCE_INPUT_SAMPLES 260.0f
#define KDM_PAN_MEASURED_LEFT 3982
#define KDM_PAN_MEASURED_RIGHT 1997
#define KDM_DENORMAL_FLOOR 1.0e-20f
/* The delay memory holds this long, so slower tempos than the measured one
 * keep their full note lengths. */
#define KDM_BUFFER_SECONDS 6

static const int KDM_TIME_DELAYS[16] = {
    3982, 5326, 5998, 7966,
    10654, 11998, 15982, 21310,
    23998, 31966, 42622, 47998,
    63982, 85294, 95998, 127966
};

static const char *const KDM_TIME_LABELS[16] = {
    "1/32", "1/16T", "1/32D", "1/16",
    "1/8T", "1/16D", "1/8", "1/4T",
    "1/8D", "1/4", "1/2T", "1/4D",
    "1/2", "1/1T", "1/2D", "1/1"
};

/* Sanitized candidate-count medians for all 128 FEEDBACK raw values. */
static const uint8_t KDM_FEEDBACK_CANDIDATES[128] = {
    2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,
    2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,
    2,2,2,2,2,2,2,2,2,3,3,2,2,3,3,3,
    3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,
    3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,
    3,3,3,4,4,3,3,4,4,4,4,4,4,4,4,4,
    4,4,4,5,5,6,5,5,5,6,6,6,6,7,6,7,
    7,7,7,7,8,7,8,11,9,12,12,12,12,12,16,19
};

/* Sanitized first-tap sample lookup at the -42 dBFS SEND vector.
 * Rows 0-9 were below detection and are represented as zero; rows 10-127
 * are the integer samples encoded by the reported dBFS values. */
static const uint8_t KDM_SEND_TAP_SAMPLES[128] = {
    0,0,0,0,0,0,0,0,0,0,7,8,9,9,10,11,
    12,12,13,14,15,15,16,17,18,19,19,20,21,22,22,23,
    24,25,25,26,27,28,28,29,30,31,31,32,33,34,34,35,
    36,37,38,38,39,40,41,41,42,43,44,44,45,46,47,47,
    48,49,50,50,51,52,53,53,54,55,56,57,57,58,59,60,
    60,61,62,63,63,64,65,66,66,67,68,69,69,70,71,72,
    72,73,74,75,76,76,77,78,79,79,80,81,82,82,83,84,
    85,85,86,87,88,88,89,90,91,91,92,93,94,95,95,96
};

static int clamp_raw(int value)
{
    if (value < KDM_RAW_MIN) return KDM_RAW_MIN;
    if (value > KDM_RAW_MAX) return KDM_RAW_MAX;
    return value;
}

static int parse_raw(const char *text, int *value)
{
    char *end;
    long parsed;
    if (!text || !value || *text == '\0') return -1;
    errno = 0;
    parsed = strtol(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0') return -1;
    if (parsed < KDM_RAW_MIN) parsed = KDM_RAW_MIN;
    if (parsed > KDM_RAW_MAX) parsed = KDM_RAW_MAX;
    *value = (int)parsed;
    return 0;
}

static int scale_measured_frames(int frames_48k, int sample_rate)
{
    long long numerator = (long long)frames_48k * sample_rate +
                          KDM_MEASURED_SAMPLE_RATE / 2;
    return (int)(numerator / KDM_MEASURED_SAMPLE_RATE);
}

int kdm_delay_frames_for_raw(int raw, int sample_rate)
{
    raw = clamp_raw(raw);
    return scale_measured_frames(KDM_TIME_DELAYS[raw > 15 ?
                                 (unsigned)raw >> 3 : (unsigned)raw],
                                 sample_rate);
}

const char *kdm_time_label_for_raw(int raw)
{
    return KDM_TIME_LABELS[clamp_raw(raw) > 15 ?
                           (unsigned)clamp_raw(raw) >> 3 :
                           (unsigned)clamp_raw(raw)];
}

int kdm_time_index_from_value(const char *value, int legacy_raw)
{
    int parsed;
    if (!value) return -1;
    for (int index = 0; index < 16; ++index)
        if (strcmp(value, KDM_TIME_LABELS[index]) == 0) return index;
    if (parse_raw(value, &parsed) != 0) return -1;
    if (legacy_raw) return parsed <= 15 ? parsed : parsed >> 3;
    return parsed <= 15 ? parsed : -1;
}

int kdm_right_delay_frames(int raw, int mode_raw, int sample_rate)
{
    long long scaled;
    int clamped = clamp_raw(raw);
    int measured_left = KDM_TIME_DELAYS[clamped > 15 ?
                                       (unsigned)clamped >> 3 :
                                       (unsigned)clamped];
    if (clamp_raw(mode_raw) < 64)
        return scale_measured_frames(measured_left, sample_rate);

    /* Only TIME raw 0 was measured with PAN. Preserve that exact point and
     * use its ratio as an explicitly unverified extrapolation elsewhere. */
    scaled = (long long)measured_left * KDM_PAN_MEASURED_RIGHT;
    scaled = (scaled + KDM_PAN_MEASURED_LEFT / 2) / KDM_PAN_MEASURED_LEFT;
    return scale_measured_frames((int)scaled, sample_rate);
}

static float raw_normalized(int raw)
{
    return (float)clamp_raw(raw) * (1.0f / 127.0f);
}

static float db_to_gain(float db)
{
    return powf(10.0f, db * 0.05f);
}

static void damping_targets(int l_raw, int h_raw,
                            float *low_gain, float *mid_gain,
                            float *high_gain)
{
    /* Sanitized measured inter-repeat low/mid/high-band losses. This is a direct
     * fit to external behavior, not a claim about the hardware topology. */
    static const float h_loss[128][3] = {
#include "ko_da_ma_h_damp.inc"
    };
    static const float l_loss[78][3] = {
#include "ko_da_ma_l_damp.inc"
    };
    int h = clamp_raw(h_raw);
    int l = clamp_raw(l_raw);
    if (l == 0 && h == 127) {
        /* Preserve the original validation state used by the exhaustive
         * FEEDBACK candidate-count mapping. */
        *low_gain = 0.8980f;
        *mid_gain = 0.2650f;
        *high_gain = 0.2650f;
        return;
    }
    const float low_fit_db = 1.70f;
    const float mid_fit_db = -3.20f;
    const float high_fit_db = -3.60f;
    float h_low = db_to_gain(h_loss[h][0] + low_fit_db);
    float h_mid = db_to_gain(h_loss[h][1] + mid_fit_db);
    float h_high = db_to_gain(h_loss[h][2] + high_fit_db);
    if (l < 50) {
        float mix = (float)l * (1.0f / 50.0f);
        *low_gain = h_low +
            (db_to_gain(l_loss[0][0] + low_fit_db) - h_low) * mix;
        *mid_gain = h_mid +
            (db_to_gain(l_loss[0][1] + mid_fit_db) - h_mid) * mix;
        *high_gain = h_high +
            (db_to_gain(l_loss[0][2] + high_fit_db) - h_high) * mix;
        return;
    }
    *low_gain = db_to_gain(l_loss[l - 50][0] + low_fit_db);
    *mid_gain = db_to_gain(l_loss[l - 50][1] + mid_fit_db);
    *high_gain = db_to_gain(l_loss[l - 50][2] + high_fit_db);
    if (h != 127) {
        *low_gain *= h_low / db_to_gain(h_loss[127][0] + low_fit_db);
        *mid_gain *= h_mid / db_to_gain(h_loss[127][1] + mid_fit_db);
        *high_gain *= h_high / db_to_gain(h_loss[127][2] + high_fit_db);
    }
}

static float feedback_target(int raw)
{
    /* Original bounded gains chosen inside the quantization interval for each
     * sanitized candidate count. No interpolation across raw controls occurs. */
    static const float gain_for_count[20] = {
        0.0f, 0.0f, 0.0f, 0.048232616f, 0.185576370f,
        0.307585510f, 0.402719115f, 0.476595543f, 0.534944125f,
        0.581945465f, 0.620509009f, 0.652668137f, 0.679868930f,
        0.703160945f, 0.723321349f, 0.740936449f, 0.756456149f,
        0.770231036f, 0.782538128f, 0.793599072f
    };
    return gain_for_count[KDM_FEEDBACK_CANDIDATES[clamp_raw(raw)]];
}

static float send_target(int raw)
{
    return (float)KDM_SEND_TAP_SAMPLES[clamp_raw(raw)] *
           (1.0f / KDM_SEND_REFERENCE_INPUT_SAMPLES);
}

/* The measured delays are note lengths at KDM_MEASURED_BPM. Scale one to the
 * current tempo, halving it while it is longer than the delay memory. */
static int tempo_frames(const kdm_state_t *state, int frames)
{
    double scaled = (double)frames * (double)state->time_scale;
    while (scaled > (double)(state->delay_buffer_frames - 1)) scaled *= 0.5;
    if (scaled < 1.0) scaled = 1.0;
    return (int)(scaled + 0.5);
}

static void update_delay_target(kdm_state_t *state)
{
    int left = tempo_frames(state, kdm_delay_frames_for_raw(
        state->params.time, state->sample_rate));
    int right = tempo_frames(state, kdm_right_delay_frames(
        state->params.time, state->params.mode, state->sample_rate));
    if (left == state->delay_to_l && right == state->delay_to_r) return;

    /* Restart from the currently dominant tap. This avoids discontinuous
     * read-head jumps without allocating or moving delay memory. */
    if (state->delay_fade_position >= state->delay_fade_frames / 2) {
        state->delay_from_l = state->delay_to_l;
        state->delay_from_r = state->delay_to_r;
    }
    state->delay_to_l = left;
    state->delay_to_r = right;
    state->delay_fade_position = 0;
}

static void update_targets(kdm_state_t *state)
{
    state->send_gain_target = send_target(state->params.send);
    state->feedback_gain_target = feedback_target(state->params.feedback);
    state->low_mix_target = raw_normalized(state->params.l_damp);
    state->high_mix_target = 1.0f - raw_normalized(state->params.h_damp);
    damping_targets(state->params.l_damp, state->params.h_damp,
                    &state->low_gain_target, &state->low_mix_target,
                    &state->high_gain_target);
    update_delay_target(state);
}

int kdm_init(kdm_state_t *state, int sample_rate)
{
    int delay;
    if (!state || (sample_rate != 44100 && sample_rate != 48000)) return -1;
    memset(state, 0, sizeof(*state));
    state->sample_rate = sample_rate;
    state->delay_buffer_frames = KDM_BUFFER_SECONDS * sample_rate + 1;
    state->time_scale = 1.0f;
    state->delay_fade_frames = (int)(KDM_DELAY_FADE_SECONDS * sample_rate + 0.5f);
    state->smooth_coefficient = 1.0f /
        (KDM_SMOOTH_TIME_SECONDS * (float)sample_rate);
    /* At 48 kHz this is exactly the prior 0.05 pole coefficient. At other
     * rates the pole retains the same decay per second. */
    state->damping_alpha = 1.0f - powf(KDM_DAMP_REFERENCE_RETAIN,
        (float)KDM_MEASURED_SAMPLE_RATE / (float)sample_rate);
    state->damping_alpha_mid = 1.0f - powf(0.70f,
        (float)KDM_MEASURED_SAMPLE_RATE / (float)sample_rate);
    state->send_delay = (float *)calloc((size_t)state->delay_buffer_frames,
                                        sizeof(float));
    state->delay_l = (float *)calloc((size_t)state->delay_buffer_frames,
                                     sizeof(float));
    state->delay_r = (float *)calloc((size_t)state->delay_buffer_frames,
                                     sizeof(float));
    if (!state->send_delay || !state->delay_l || !state->delay_r) {
        kdm_destroy(state);
        return -1;
    }

    state->params.time = 0;
    state->params.feedback = 0;
    state->params.send = 127;
    state->params.l_damp = 0;
    state->params.h_damp = 127;
    state->params.mode = 0;
    delay = kdm_delay_frames_for_raw(state->params.time, sample_rate);
    state->delay_from_l = delay;
    state->delay_from_r = delay;
    state->delay_to_l = delay;
    state->delay_to_r = delay;
    state->delay_fade_position = state->delay_fade_frames;
    update_targets(state);
    state->send_gain = state->send_gain_target;
    state->feedback_gain = state->feedback_gain_target;
    state->low_mix = state->low_mix_target;
    state->high_mix = state->high_mix_target;
    return 0;
}

void kdm_destroy(kdm_state_t *state)
{
    if (!state) return;
    free(state->send_delay);
    free(state->delay_l);
    free(state->delay_r);
    state->send_delay = NULL;
    state->delay_l = NULL;
    state->delay_r = NULL;
}

int kdm_set_param(kdm_state_t *state, const char *key, const char *value)
{
    int raw;
    int *target = NULL;
    if (!state || !key) return -1;
    if (strcmp(key, "time") == 0) {
        raw = kdm_time_index_from_value(value, 0);
        if (raw < 0) return -1;
        target = &state->params.time;
    } else if (parse_raw(value, &raw) != 0) return -1;
    else if (strcmp(key, "feedback") == 0) target = &state->params.feedback;
    else if (strcmp(key, "send") == 0) target = &state->params.send;
    else if (strcmp(key, "l_damp") == 0) target = &state->params.l_damp;
    else if (strcmp(key, "h_damp") == 0) target = &state->params.h_damp;
    else if (strcmp(key, "mode") == 0) target = &state->params.mode;
    else return -1;
    *target = raw;
    update_targets(state);
    return 0;
}

void kdm_set_tempo(kdm_state_t *state, float bpm)
{
    if (!state || !(bpm >= 20.0f && bpm <= 300.0f)) return;
    state->time_scale = KDM_MEASURED_BPM / bpm;
    update_delay_target(state);
}

int kdm_get_raw(const kdm_state_t *state, const char *key, int *value)
{
    if (!state || !key || !value) return -1;
    if (strcmp(key, "time") == 0) *value = state->params.time;
    else if (strcmp(key, "feedback") == 0) *value = state->params.feedback;
    else if (strcmp(key, "send") == 0) *value = state->params.send;
    else if (strcmp(key, "l_damp") == 0) *value = state->params.l_damp;
    else if (strcmp(key, "h_damp") == 0) *value = state->params.h_damp;
    else if (strcmp(key, "mode") == 0) *value = state->params.mode;
    else return -1;
    return 0;
}

static int wrap_read_index(int write_index, int delay, int buffer_frames)
{
    int index = write_index - delay;
    if (index < 0) index += buffer_frames;
    return index;
}

static float read_crossfaded(const float *buffer, int write_index,
                             int from_delay, int to_delay, int buffer_frames,
                             float fade)
{
    float from = buffer[wrap_read_index(write_index, from_delay, buffer_frames)];
    float to = buffer[wrap_read_index(write_index, to_delay, buffer_frames)];
    return from + (to - from) * fade;
}

static float clamp_unit(float value)
{
    if (!isfinite(value)) return 0.0f;
    if (value > 1.0f) return 1.0f;
    if (value < -1.0f) return -1.0f;
    return value;
}

static float zap_denormal(float value)
{
    if (!isfinite(value) || (value > -KDM_DENORMAL_FLOOR &&
                             value < KDM_DENORMAL_FLOOR)) return 0.0f;
    return value;
}

static float damp_feedback(float input, float *lowpass, float *midpass,
                           float low_gain, float mid_gain, float high_gain,
                           float low_alpha, float mid_alpha)
{
    *lowpass = zap_denormal(*lowpass + low_alpha * (input - *lowpass));
    *midpass = zap_denormal(*midpass + mid_alpha * (input - *midpass));
    return high_gain * input + (mid_gain - high_gain) * *midpass +
           (low_gain - mid_gain) * *lowpass;
}

static void kdm_process_sample(kdm_state_t *state, float input_l, float input_r,
                               float *output_l, float *output_r)
{
    float mono = 0.5f * (input_l + input_r);
    float fade = 1.0f;
    float first_l;
    float first_r;
    float repeat_l;
    float repeat_r;
    float feedback_l;
    float feedback_r;

    state->send_gain = zap_denormal(state->send_gain +
        (state->send_gain_target - state->send_gain) *
        state->smooth_coefficient);
    state->feedback_gain = zap_denormal(state->feedback_gain +
        (state->feedback_gain_target - state->feedback_gain) *
        state->smooth_coefficient);
    state->low_mix = zap_denormal(state->low_mix +
        (state->low_mix_target - state->low_mix) * state->smooth_coefficient);
    state->high_mix = zap_denormal(state->high_mix +
        (state->high_mix_target - state->high_mix) * state->smooth_coefficient);

    if (state->delay_fade_position < state->delay_fade_frames) {
        fade = (float)state->delay_fade_position /
               (float)state->delay_fade_frames;
        ++state->delay_fade_position;
    } else {
        state->delay_from_l = state->delay_to_l;
        state->delay_from_r = state->delay_to_r;
    }

    first_l = read_crossfaded(state->send_delay, state->write_index,
                              state->delay_from_l, state->delay_to_l,
                              state->delay_buffer_frames, fade);
    first_r = read_crossfaded(state->send_delay, state->write_index,
                              state->delay_from_r, state->delay_to_r,
                              state->delay_buffer_frames, fade);
    repeat_l = read_crossfaded(state->delay_l, state->write_index,
                               state->delay_from_l, state->delay_to_l,
                               state->delay_buffer_frames, fade);
    repeat_r = read_crossfaded(state->delay_r, state->write_index,
                               state->delay_from_r, state->delay_to_r,
                               state->delay_buffer_frames, fade);
    feedback_l = damp_feedback(first_l, &state->lowpass_l,
                               &state->lowpass_mid_l, state->low_gain_target,
                               state->low_mix_target, state->high_gain_target,
                               state->damping_alpha, state->damping_alpha_mid) +
                 repeat_l * state->feedback_gain;
    feedback_r = damp_feedback(first_r, &state->lowpass_r,
                               &state->lowpass_mid_r, state->low_gain_target,
                               state->low_mix_target, state->high_gain_target,
                               state->damping_alpha, state->damping_alpha_mid) +
                 repeat_r * state->feedback_gain;
    state->send_delay[state->write_index] = zap_denormal(clamp_unit(
        mono * state->send_gain));
    state->delay_l[state->write_index] = zap_denormal(clamp_unit(feedback_l));
    state->delay_r[state->write_index] = zap_denormal(clamp_unit(feedback_r));
    *output_l = input_l + first_l + repeat_l;
    *output_r = input_r + first_r + repeat_r;
    if (++state->write_index >= state->delay_buffer_frames)
        state->write_index = 0;
}

void kdm_process(kdm_state_t *state, int16_t *audio, int frames)
{
    if (!state || !state->send_delay || !state->delay_l || !state->delay_r ||
        !audio || frames <= 0) return;
    for (int frame = 0; frame < frames; ++frame) {
        float output_l;
        float output_r;
        kdm_process_sample(state,
            esspee_i16_to_float(audio[frame * 2]),
            esspee_i16_to_float(audio[frame * 2 + 1]),
            &output_l, &output_r);
        audio[frame * 2] = esspee_float_to_i16(output_l);
        audio[frame * 2 + 1] = esspee_float_to_i16(output_r);
    }
}
