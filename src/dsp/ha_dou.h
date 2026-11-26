#ifndef ESSPEE_HA_DOU_H
#define ESSPEE_HA_DOU_H

#include <stdint.h>

#define HADOU_RAW_MIN 0
#define HADOU_RAW_MAX 127
#define HADOU_MEASURED_SAMPLE_RATE 48000

/* Documented LOW CUT enum: FLAT, 20, 25, 31, 40, 50, 63, 80, 100, 125, 160,
 * 200, 250, 315, 400, 500, 630, 800 (Hz) — 18 values, raw 0..17. */
#define HADOU_LOW_CUT_COUNT 18

/* Documented HIGH CUT enum: 630, 800, 1000, 1250, 1600, 2000, 2500, 3150,
 * 4000, 5000, 6300, 8000, 10000, 12500, FLAT (Hz) — 15 values, raw 0..14. */
#define HADOU_HIGH_CUT_COUNT 15

typedef struct {
    int mod_depth;   /* 0..127, maps to documented 0..100 */
    int time;         /* 0..127, maps to documented 0..100 */
    int level;        /* 0..127, maps to documented 0..100 */
    int low_cut;      /* 0..17, enum index into LOW_CUT_FREQS */
    int high_cut;     /* 0..14, enum index into HIGH_CUT_FREQS */
    int pre_delay;    /* 0..127, maps to documented 0..100 msec */
} hadou_params_t;

typedef struct {
    hadou_params_t params;
    float *delay_l;
    float *delay_r;
    int sample_rate;
    int delay_buffer_frames;
    int write_index;

    /* Pre-delay read position (samples before the write head). */
    int pre_delay_frames;
    int pre_delay_frames_target;

    /* Modulated delay read position. */
    float mod_phase;
    float mod_rate_hz;
    float mod_depth_frames;
    float mod_depth_frames_target;

    /* Feedback / decay. */
    float feedback_gain;
    float feedback_gain_target;

    /* Wet level. */
    float wet_gain;
    float wet_gain_target;

    /* Smoothing. */
    float smooth_coefficient;

    /* Low-cut (high-pass) one-pole state, per channel. */
    float hp_l;
    float hp_r;

    /* High-cut (low-pass) one-pole state, per channel. */
    float lp_l;
    float lp_r;

    /* Denormal floor. */
    float denormal_floor;
} hadou_state_t;

int hadou_init(hadou_state_t *state, int sample_rate);
void hadou_destroy(hadou_state_t *state);
void hadou_process(hadou_state_t *state, int16_t *audio, int frames);
int hadou_set_param(hadou_state_t *state, const char *key, const char *value);
int hadou_get_raw(const hadou_state_t *state, const char *key, int *value);

/* Exposed for the manifest/ui to enumerate the documented enum values. */
extern const float HADOU_LOW_CUT_FREQS[HADOU_LOW_CUT_COUNT];
extern const float HADOU_HIGH_CUT_FREQS[HADOU_HIGH_CUT_COUNT];
extern const char *const HADOU_LOW_CUT_LABELS[HADOU_LOW_CUT_COUNT];
extern const char *const HADOU_HIGH_CUT_LABELS[HADOU_HIGH_CUT_COUNT];

#endif
