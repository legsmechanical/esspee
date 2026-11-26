/*
 * Slicer — clean-room, table-driven amplitude slicer.
 *
 * The lookup tables in slicer_tables.inc are a mechanical transcription of
 * approved sanitized behavioral specification SLICER-MEASURED-001. They are
 * observable output measurements, not vendor sequencer data or coefficients.
 * The sustained envelopes do not uniquely identify the MODE transient law;
 * LEGATO therefore uses linear interpolation and SLASH uses bin-held edges.
 */

#include "slicer.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "esspee_dsp.h"
#include "slicer_tables.inc"

#define SLICER_REFERENCE_CYCLE_SECONDS 1.221
#define SLICER_REFERENCE_SPEED_HZ 19.729729729729726

static int clamp_raw(int raw)
{
    if (raw < SLICER_RAW_MIN) return SLICER_RAW_MIN;
    if (raw > SLICER_RAW_MAX) return SLICER_RAW_MAX;
    return raw;
}

static int parse_raw(const char *text, int *raw)
{
    char *end;
    long value;
    if (!text || !raw || *text == '\0') return -1;
    value = strtol(text, &end, 10);
    if (end == text || *end != '\0') return -1;
    *raw = clamp_raw((int)value);
    return 0;
}

int slicer_pattern_for_raw(int raw)
{
    return clamp_raw(raw) / 4 + 1;
}

int slicer_pattern_index_for_raw(int raw)
{
    return slicer_pattern_for_raw(raw) - 1;
}

int slicer_pattern_raw_for_index(int index)
{
    if (index < 0) index = 0;
    if (index >= SLICER_PATTERN_COUNT) index = SLICER_PATTERN_COUNT - 1;
    return index * 4;
}

float slicer_depth_for_raw(int raw)
{
    return SLICER_DEPTH[clamp_raw(raw)];
}

float slicer_shuffle_depth_for_raw(int raw)
{
    return SLICER_SHUFFLE_DEPTH[clamp_raw(raw)];
}

float slicer_speed_hz_for_raw(int raw, int sync)
{
    return sync ? SLICER_SPEED_SYNC_ON[clamp_raw(raw)]
                : SLICER_SPEED_SYNC_OFF[clamp_raw(raw)];
}

float slicer_envelope_value(int pattern, int bin)
{
    if (pattern < 1) pattern = 1;
    if (pattern > SLICER_PATTERN_COUNT) pattern = SLICER_PATTERN_COUNT;
    if (bin < 0) bin = 0;
    if (bin >= SLICER_ENVELOPE_BINS) bin = SLICER_ENVELOPE_BINS - 1;
    return SLICER_ENVELOPES[pattern - 1][bin];
}

static float envelope_at_phase(const slicer_state_t *state)
{
    int pattern = slicer_pattern_for_raw(state->params.pattern) - 1;
    double position = state->phase * (double)SLICER_ENVELOPE_BINS;
    int first = (int)position;
    int second = (first + 1) & (SLICER_ENVELOPE_BINS - 1);
    float a = SLICER_ENVELOPES[pattern][first];
    float value;

    if (state->params.mode < 64) {
        float fraction = (float)(position - (double)first);
        value = a + (SLICER_ENVELOPES[pattern][second] - a) * fraction;
    } else {
        value = a;
    }

    /* Preserve each published pattern's shape while mapping its measured
     * extrema to the selected DEPTH. SHUFFLE follows its complete measured
     * attenuation curve relative to the raw-0 reference capture. */
    {
        float minimum = SLICER_ENVELOPE_MIN[pattern];
        float maximum = SLICER_ENVELOPE_MAX[pattern];
        float normalized = (value - minimum) / (maximum - minimum);
        float depth = slicer_depth_for_raw(state->params.depth) *
            (slicer_shuffle_depth_for_raw(state->params.shuffle) /
             SLICER_SHUFFLE_DEPTH[0]);
        if (normalized < 0.0f) normalized = 0.0f;
        if (normalized > 1.0f) normalized = 1.0f;
        if (depth > 1.0f) depth = 1.0f;
        return 1.0f - depth + depth * normalized;
    }
}

int slicer_init(slicer_state_t *state, int sample_rate)
{
    if (!state || (sample_rate != 44100 && sample_rate != 48000)) return -1;
    memset(state, 0, sizeof(*state));
    state->sample_rate = sample_rate;
    state->params.pattern = 0;
    state->params.speed = 64;
    state->params.depth = 127;
    state->params.shuffle = 0;
    state->params.mode = 0;
    state->params.sync = 0;
    return 0;
}

void slicer_destroy(slicer_state_t *state)
{
    (void)state;
}

int slicer_set_param(slicer_state_t *state, const char *key, const char *value)
{
    int raw;
    int *target;
    if (!state || !key || parse_raw(value, &raw) != 0) return -1;
    if (strcmp(key, "slicer_pattern") == 0) target = &state->params.pattern;
    else if (strcmp(key, "slicer_speed") == 0) target = &state->params.speed;
    else if (strcmp(key, "slicer_depth") == 0) target = &state->params.depth;
    else if (strcmp(key, "slicer_shuffle") == 0) target = &state->params.shuffle;
    else if (strcmp(key, "slicer_mode") == 0) target = &state->params.mode;
    else if (strcmp(key, "slicer_sync") == 0) target = &state->params.sync;
    else return -1;
    *target = raw;
    return 0;
}

int slicer_get_raw(const slicer_state_t *state, const char *key, int *value)
{
    if (!state || !key || !value) return -1;
    if (strcmp(key, "slicer_pattern") == 0) *value = state->params.pattern;
    else if (strcmp(key, "slicer_speed") == 0) *value = state->params.speed;
    else if (strcmp(key, "slicer_depth") == 0) *value = state->params.depth;
    else if (strcmp(key, "slicer_shuffle") == 0) *value = state->params.shuffle;
    else if (strcmp(key, "slicer_mode") == 0) *value = state->params.mode;
    else if (strcmp(key, "slicer_sync") == 0) *value = state->params.sync;
    else return -1;
    return 0;
}

void slicer_process(slicer_state_t *state, int16_t *audio, int frames)
{
    double measured_hz;
    double cycle_hz;
    double phase_increment;
    if (!state || !audio || frames <= 0) return;

    measured_hz = (double)slicer_speed_hz_for_raw(
        state->params.speed, state->params.sync >= 64);
    cycle_hz = measured_hz /
        (SLICER_REFERENCE_SPEED_HZ * SLICER_REFERENCE_CYCLE_SECONDS);
    phase_increment = cycle_hz / (double)state->sample_rate;

    for (int frame = 0; frame < frames; ++frame) {
        float gain = envelope_at_phase(state);
        float left = esspee_i16_to_float(audio[frame * 2]) * gain;
        float right = esspee_i16_to_float(audio[frame * 2 + 1]) * gain;
        audio[frame * 2] = esspee_float_to_i16(left);
        audio[frame * 2 + 1] = esspee_float_to_i16(right);
        state->phase += phase_increment;
        if (state->phase >= 1.0) state->phase -= floor(state->phase);
    }
}
