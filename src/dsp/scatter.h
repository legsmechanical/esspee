#ifndef ESSPEE_SCATTER_H
#define ESSPEE_SCATTER_H

#include <stdint.h>

typedef struct {
    int type;
    int depth;
    int enabled;
    int speed;
} scatter_params_t;

typedef struct {
    scatter_params_t params;
    float *buffer_l;
    float *buffer_r;
    int sample_rate;
    int buffer_frames;
    int step_frames;
    int write_index;
    int64_t rendered_frames;
} scatter_state_t;

int scatter_init(scatter_state_t *state, int sample_rate);
void scatter_destroy(scatter_state_t *state);
void scatter_process(scatter_state_t *state, int16_t *audio, int frames);
int scatter_set_param(scatter_state_t *state, const char *key, const char *value);
/* Restore a serialized zero-based parameter value without interpreting it as
 * a front-panel enum label. */
int scatter_set_param_index(scatter_state_t *state, const char *key, int value);
int scatter_get_param(const scatter_state_t *state, const char *key, int *value);
int scatter_step_frames(const scatter_state_t *state);
int scatter_source_step(int type, int pattern_step, int speed);

#endif
