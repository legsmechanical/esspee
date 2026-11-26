#ifndef ESSPEE_DSP_H
#define ESSPEE_DSP_H

#include <math.h>
#include <stdint.h>

/* Canonical rate of the sanitized Ko-Da-Ma measurement mappings. Runtime
 * instances may derive host-rate timing from these 48 kHz reference values. */
#define ESSPEE_SAMPLE_RATE 48000

static inline float esspee_i16_to_float(int16_t sample)
{
    return (float)sample * (1.0f / 32768.0f);
}

static inline int16_t esspee_float_to_i16(float sample)
{
    float scaled;
    if (!isfinite(sample)) return 0;
    if (sample >= 1.0f) return INT16_MAX;
    if (sample <= -1.0f) return INT16_MIN;

    /* The normalized int16 grid is n / 32768. Rounding on that grid makes
     * every int16 value survive an int16 -> float -> int16 round trip. */
    scaled = sample * 32768.0f;
    if (scaled >= 0.0f) return (int16_t)(scaled + 0.5f);
    return (int16_t)(scaled - 0.5f);
}

#endif
