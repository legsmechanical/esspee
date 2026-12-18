#ifndef ESSPEE_KO_DA_MA_H
#define ESSPEE_KO_DA_MA_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KDM_RAW_MIN 0
#define KDM_RAW_MAX 127
#define KDM_MEASURED_SAMPLE_RATE 48000
#define KDM_MAX_MEASURED_DELAY_FRAMES 127966
/* The tempo the delays were measured at: 1/1 is 127,966 frames. */
#define KDM_MEASURED_BPM 90.0f

typedef struct {
    int time;
    int feedback;
    int send;
    int l_damp;
    int h_damp;
    int mode;
} kdm_params_t;

typedef struct {
    kdm_params_t params;
    float *send_delay;
    float *delay_l;
    float *delay_r;
    int sample_rate;
    int delay_buffer_frames;
    int delay_fade_frames;
    int write_index;

    int delay_from_l;
    int delay_from_r;
    int delay_to_l;
    int delay_to_r;
    int delay_fade_position;
    float time_scale;

    float send_gain;
    float send_gain_target;
    float feedback_gain;
    float feedback_gain_target;
    float low_mix;
    float low_mix_target;
    float high_mix;
    float high_mix_target;
    float low_gain_target;
    float high_gain_target;
    float smooth_coefficient;
    float damping_alpha;
    float damping_alpha_mid;

    float lowpass_l;
    float lowpass_r;
    float lowcut_l;
    float lowcut_r;
    float lowpass_mid_l;
    float lowpass_mid_r;
} kdm_state_t;

int kdm_init(kdm_state_t *state, int sample_rate);
void kdm_destroy(kdm_state_t *state);
void kdm_process(kdm_state_t *state, int16_t *audio, int frames);
int kdm_set_param(kdm_state_t *state, const char *key, const char *value);
/* Follow a tempo: the measured delays are note lengths at KDM_MEASURED_BPM. */
void kdm_set_tempo(kdm_state_t *state, float bpm);
int kdm_get_raw(const kdm_state_t *state, const char *key, int *value);
const char *kdm_time_label_for_raw(int raw);
int kdm_time_index_from_value(const char *value, int legacy_raw);
int kdm_delay_frames_for_raw(int raw, int sample_rate);
int kdm_right_delay_frames(int raw, int mode_raw, int sample_rate);

#ifdef __cplusplus
}
#endif

#endif
