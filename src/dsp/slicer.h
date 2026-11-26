#ifndef ESSPEE_SLICER_H
#define ESSPEE_SLICER_H

#include <stdint.h>

#define SLICER_RAW_MIN 0
#define SLICER_RAW_MAX 127
#define SLICER_PATTERN_COUNT 32
#define SLICER_ENVELOPE_BINS 128

typedef struct {
    int pattern;
    int speed;
    int depth;
    int shuffle;
    int mode;
    int sync;
} slicer_params_t;

typedef struct {
    slicer_params_t params;
    int sample_rate;
    double phase;
} slicer_state_t;

int slicer_init(slicer_state_t *state, int sample_rate);
void slicer_destroy(slicer_state_t *state);
void slicer_process(slicer_state_t *state, int16_t *audio, int frames);
int slicer_set_param(slicer_state_t *state, const char *key, const char *value);
int slicer_get_raw(const slicer_state_t *state, const char *key, int *value);

/* Measurement-table accessors used by regression tests and diagnostics. */
int slicer_pattern_for_raw(int raw);
int slicer_pattern_index_for_raw(int raw);
int slicer_pattern_raw_for_index(int index);
float slicer_depth_for_raw(int raw);
float slicer_shuffle_depth_for_raw(int raw);
float slicer_speed_hz_for_raw(int raw, int sync);
float slicer_envelope_value(int pattern, int bin);

#endif
