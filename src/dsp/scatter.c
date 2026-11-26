/*
 * Scatter effect — gated multi-tap delay model.
 *
 * Public parameter names and value sets follow Roland's documentation.
 * Gate patterns, base delays, and tap parameters from RECON-010
 * shortburst cross-correlation analysis. Wet gain and dry/wet balance from
 * RECON-008
 * differential validation.
 *
 * Model: the scatter is a multi-tap delay with a short base delay
 * (~500-650 samples at 48 kHz, varies by TYPE). A 32-step gate pattern
 * controls which output steps produce sound (binary on/off). When the
 * gate is on, the wet signal (multi-tap delay reads) replaces the dry.
 * When off, the output is silent (dry is attenuated to near-zero at
 * max DEPTH).
 */

#include "scatter.h"

#include <stdlib.h>
#include <string.h>

#include "esspee_dsp.h"

#define SCATTER_TYPE_COUNT 10
#define SCATTER_DEPTH_COUNT 10
#define SCATTER_MAX_TAPS 6
#define SCATTER_GATE_LEN 32

/* Replay source offsets: SCATTER_SRC[TYPE][DEPTH][32].
 * 0 = dry pass-through, N = replay content from N steps back.
 * Decoded from DEPTH-grid tone substitution (RECON-013),
 * rotated 16 steps into implementation phase (captures began
 * mid-cycle; rotation search peaked at r=16, 77% agreement). */
static const uint8_t SCATTER_SRC[SCATTER_TYPE_COUNT][SCATTER_DEPTH_COUNT][SCATTER_GATE_LEN] = {
    { /* TYPE 1 */
        {0,3,3,3,3,3,3,0,0,0,0,0,0,0,0,3,0,0,0,0,0,0,0,0,0,3,3,3,0,0,0,0},
        {3,3,4,0,0,0,0,0,0,0,0,3,3,3,0,0,0,0,0,0,0,0,3,3,3,0,0,0,0,0,3,3},
        {4,4,4,5,1,1,1,4,4,1,1,1,4,4,4,1,0,1,0,3,1,1,1,4,4,1,1,1,1,1,1,4},
        {0,0,4,5,1,1,1,4,4,4,1,1,4,4,4,1,0,1,0,3,1,1,1,4,4,4,1,1,1,1,1,6},
        {0,4,4,5,1,1,1,4,4,1,1,2,4,4,4,1,0,1,0,3,1,2,3,4,4,1,1,1,1,1,1,6},
        {0,4,4,6,1,1,1,4,4,1,1,2,4,4,4,1,0,1,0,3,1,2,3,4,4,1,1,1,1,1,1,6},
        {5,6,7,0,1,5,5,6,0,0,0,5,7,5,5,6,5,6,7,0,0,5,5,6,5,6,7,2,4,0,1,2},
        {3,6,7,1,1,2,6,7,0,1,2,3,7,0,6,7,8,6,7,0,1,2,6,7,0,6,7,0,3,5,1,2},
        {3,6,7,1,1,2,6,7,0,1,2,6,7,0,6,7,8,6,7,0,2,3,6,7,0,6,7,0,4,5,1,2},
        {0,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1},
    },
    { /* TYPE 2 */
        {4,4,4,4,1,1,1,1,1,1,1,1,4,4,4,1,0,1,1,1,1,1,1,4,4,1,1,1,1,1,1,4},
        {4,4,4,5,1,1,1,1,1,1,1,1,4,4,4,1,0,1,1,1,1,1,1,4,4,1,1,1,1,1,1,4},
        {4,4,4,5,1,1,1,4,4,1,1,1,4,4,4,1,0,1,0,3,1,1,1,4,4,1,1,1,1,1,1,4},
        {0,4,4,5,1,1,1,4,4,1,1,1,4,4,4,1,0,1,0,3,1,1,1,4,4,1,1,1,1,1,1,6},
        {0,4,4,5,1,1,1,4,4,1,1,2,4,4,4,1,0,1,0,3,1,2,3,4,4,1,1,1,1,1,1,6},
        {0,4,4,6,1,1,1,4,4,1,1,2,4,4,4,1,0,1,0,3,1,2,3,4,4,1,1,1,1,1,1,6},
        {5,5,7,0,1,1,5,7,0,0,0,5,7,7,5,7,5,5,7,0,0,0,5,7,5,5,7,3,4,0,1,2},
        {3,6,7,7,1,2,6,7,0,1,2,3,7,0,6,7,8,6,7,0,1,2,6,7,0,6,7,0,3,5,1,2},
        {3,6,7,7,1,2,6,7,0,1,2,6,7,0,6,7,8,6,7,0,1,2,6,7,0,6,7,0,4,5,1,2},
        {0,0,0,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1},
    },
    { /* TYPE 3 */
        {3,3,3,0,0,0,0,4,4,4,4,3,3,3,0,0,0,0,0,0,4,4,3,3,0,0,0,0,4,4,4,4},
        {3,3,3,0,0,0,0,4,4,4,4,3,3,3,0,0,0,0,0,0,4,4,3,3,0,0,0,0,4,4,4,4},
        {5,4,4,5,1,1,1,1,5,5,5,5,4,5,5,1,0,1,1,0,0,5,5,4,5,1,1,1,1,5,5,5},
        {4,5,5,0,0,0,0,4,4,4,4,3,4,0,0,0,0,0,0,0,4,4,3,5,0,0,0,0,4,4,4,4},
        {4,5,7,0,0,0,0,4,4,4,4,3,4,5,0,0,0,0,0,0,4,4,5,5,0,0,0,0,4,4,4,4},
        {6,6,7,8,1,1,1,1,5,6,6,6,4,5,1,1,8,1,1,0,0,5,5,5,0,1,1,1,1,5,5,5},
        {3,1,2,1,1,1,1,1,5,1,2,2,3,5,6,1,0,1,1,0,2,3,3,3,7,1,1,1,1,5,5,2},
        {3,7,7,1,1,1,1,4,5,1,2,3,4,5,6,1,0,1,0,3,2,3,4,6,7,1,1,1,4,5,5,2},
        {0,6,7,8,2,3,6,7,8,1,2,6,6,7,2,2,8,8,2,2,4,5,6,6,7,1,2,3,8,3,5,6},
        {0,0,0,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1},
    },
    { /* TYPE 4 */
        {5,4,4,4,1,1,1,1,5,5,5,5,4,4,4,1,0,1,1,0,0,5,5,4,4,1,1,1,1,5,5,5},
        {3,3,3,0,0,0,0,4,4,4,4,3,3,3,0,0,0,0,0,0,4,4,3,3,0,0,0,0,4,4,4,4},
        {5,4,4,5,1,1,1,1,5,5,5,5,4,5,5,1,0,1,1,0,0,5,5,4,5,1,1,1,1,5,5,5},
        {5,4,4,5,1,1,1,1,5,5,5,5,4,5,5,1,0,1,1,0,0,5,5,4,5,1,1,1,1,5,5,5},
        {5,4,4,6,1,1,1,1,5,5,5,5,4,5,6,1,0,1,1,0,0,5,5,4,5,1,1,1,1,5,5,5},
        {3,4,5,0,0,0,0,4,4,4,4,3,4,5,0,0,0,0,0,0,4,4,3,4,0,0,0,0,4,4,4,4},
        {1,1,1,6,1,1,1,1,5,1,1,1,1,5,6,1,0,1,1,3,1,1,1,1,5,1,1,1,1,5,5,1},
        {1,4,4,4,1,1,1,4,4,1,1,1,4,4,5,1,0,1,0,3,1,1,1,4,4,1,1,1,4,4,4,1},
        {3,6,7,7,1,2,6,6,7,1,2,3,6,7,1,1,8,6,7,7,1,2,6,6,7,1,2,2,6,7,1,2},
        {0,0,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1},
    },
    { /* TYPE 5 */
        {3,3,3,0,0,0,0,4,4,4,4,3,3,3,0,0,0,0,0,0,4,4,3,3,0,0,0,0,4,4,4,4},
        {5,4,4,5,1,1,1,1,5,5,5,5,4,5,5,1,0,1,1,0,0,5,5,4,5,1,1,1,1,5,5,5},
        {3,4,5,0,0,0,0,4,4,4,4,3,4,5,0,0,0,0,0,0,4,4,3,4,0,0,0,0,4,4,4,4},
        {5,4,4,6,1,1,1,1,5,1,1,1,1,2,3,1,0,1,1,0,1,1,1,0,0,1,1,1,1,5,5,5},
        {5,4,5,6,1,1,1,1,6,1,2,2,2,2,1,1,0,1,1,1,1,2,2,0,0,1,1,1,1,5,5,5},
        {5,4,5,6,1,1,1,1,5,1,1,2,1,2,3,1,0,1,1,0,1,2,2,0,0,1,1,1,1,5,5,5},
        {3,4,5,0,1,1,2,4,0,0,1,1,2,0,0,0,8,1,0,0,1,1,0,0,0,0,0,0,4,4,4,4},
        {3,4,5,0,1,2,3,4,0,0,1,1,2,0,0,0,8,1,8,0,1,1,0,0,0,0,0,0,4,4,4,4},
        {3,4,5,0,2,3,5,4,0,1,2,1,2,3,0,0,8,1,0,0,1,2,0,0,0,0,0,0,4,5,1,0},
        {0,1,1,0,1,1,1,0,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1},
    },
    { /* TYPE 6 */
        {3,3,3,0,0,0,0,4,4,4,4,3,3,3,0,0,0,0,0,0,4,4,3,3,0,0,0,0,4,4,4,4},
        {3,3,4,0,0,0,0,4,4,4,4,3,4,4,0,0,0,0,0,0,4,4,3,4,0,0,0,0,4,4,4,4},
        {3,4,5,0,0,0,0,4,4,4,4,3,4,5,0,0,0,0,0,0,4,4,3,4,0,0,0,0,4,4,4,4},
        {5,4,5,6,1,1,1,1,5,1,1,1,1,2,3,1,0,1,1,3,1,1,1,0,0,1,1,1,1,5,5,5},
        {5,4,5,6,1,1,1,1,5,1,1,2,1,2,3,1,0,1,1,3,1,2,2,0,0,1,1,1,1,5,5,5},
        {5,4,5,6,1,1,1,1,5,1,1,2,1,2,3,1,0,1,1,0,1,2,2,0,0,1,1,1,1,5,5,5},
        {3,4,5,0,1,1,2,4,0,0,1,1,2,3,0,0,8,1,0,0,2,2,0,0,0,0,0,0,4,4,4,4},
        {3,4,5,0,1,1,3,4,0,1,1,0,1,2,0,0,8,1,2,0,1,1,0,0,0,0,0,0,4,4,4,4},
        {3,4,5,0,2,2,5,4,0,1,2,1,2,0,0,0,8,1,2,0,1,2,0,0,0,0,0,0,4,5,1,0},
        {0,1,1,0,1,1,1,0,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1},
    },
    { /* TYPE 7 */
        {1,1,2,2,1,1,1,2,1,1,1,1,1,1,2,1,0,1,2,2,1,1,1,2,1,1,1,1,1,1,2,1},
        {0,1,1,0,0,1,1,1,0,1,1,1,0,1,1,0,0,1,1,0,0,1,1,1,0,1,1,1,0,1,1,0},
        {8,0,1,0,0,1,1,1,0,1,1,1,0,1,1,0,8,0,1,0,0,1,1,1,0,1,1,1,0,1,1,0},
        {8,1,1,0,0,1,1,1,8,1,1,1,0,1,1,8,8,1,1,0,0,1,1,1,8,1,1,1,0,1,1,8},
        {8,0,1,1,0,1,1,1,8,0,1,1,0,1,1,1,8,0,1,1,0,1,1,1,8,0,1,1,0,1,1,1},
        {2,1,1,2,2,1,1,2,2,1,1,2,2,1,1,2,0,1,1,2,2,1,1,2,2,1,1,2,2,1,1,2},
        {2,1,2,3,2,1,2,2,2,1,1,2,2,2,3,2,0,1,2,1,2,1,2,2,2,1,1,2,2,2,3,2},
        {2,7,0,1,2,2,1,2,2,1,2,3,2,8,1,2,0,7,0,1,2,2,1,2,2,1,2,3,2,8,1,2},
        {2,4,5,6,2,8,1,2,3,7,0,1,7,8,1,2,0,4,5,6,2,8,1,2,3,7,0,1,7,8,1,2},
        {0,0,1,1,1,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,1,1,1,1,1,1,1,1,1,1},
    },
    { /* TYPE 8 */
        {0,1,1,0,0,0,1,0,0,0,0,0,0,1,0,0,0,1,1,0,0,0,1,0,0,0,0,0,0,1,0,0},
        {8,1,1,0,0,1,1,8,0,1,1,0,0,0,1,0,8,1,1,0,0,1,1,8,0,1,1,0,0,0,1,0},
        {8,0,1,0,0,1,1,1,0,0,1,1,0,1,1,0,8,0,1,0,0,1,1,1,0,0,1,1,0,0,1,0},
        {8,1,1,0,0,1,1,1,8,1,1,1,0,1,1,1,8,1,1,0,0,1,1,1,8,1,1,1,0,1,1,1},
        {2,1,1,2,2,1,1,2,2,1,1,2,2,1,1,2,0,1,1,2,2,1,1,2,2,1,1,2,2,1,1,2},
        {8,0,1,1,0,1,1,1,8,0,1,1,0,1,1,1,8,0,1,1,0,1,1,1,8,0,1,1,0,1,1,1},
        {8,1,0,1,0,1,1,1,8,1,1,1,1,8,1,1,8,1,0,1,0,1,1,1,8,1,1,1,1,8,1,1},
        {2,7,0,1,2,2,1,2,2,1,0,1,2,8,1,2,0,7,0,1,2,2,1,2,2,1,0,1,2,8,1,2},
        {2,4,5,6,2,8,1,2,3,7,0,1,7,8,1,2,0,4,5,6,2,8,1,2,3,7,0,1,7,8,1,2},
        {0,0,1,0,1,0,1,1,1,1,1,1,0,1,1,1,1,1,1,0,1,0,1,1,1,1,1,1,1,1,1,1},
    },
    { /* TYPE 9 */
        {2,0,1,1,3,4,0,0,0,0,0,0,0,0,0,0,8,0,0,0,0,0,0,0,0,0,0,0,3,4,6,0},
        {2,4,5,6,1,1,1,1,1,1,1,1,1,1,2,4,8,1,1,1,1,1,1,1,1,3,4,6,0,2,1,1},
        {3,4,5,6,1,1,4,4,4,1,1,1,1,1,3,5,8,0,0,3,1,1,1,1,1,3,4,6,0,2,1,2},
        {3,4,5,6,1,1,1,4,4,1,1,1,1,1,1,4,0,1,0,2,1,1,1,1,1,3,4,6,0,2,1,2},
        {2,4,5,6,1,1,1,4,4,1,1,1,1,1,1,4,0,1,0,3,1,1,1,1,1,3,5,5,7,1,3,2},
        {5,5,7,0,1,2,5,5,5,5,5,0,1,3,5,6,5,5,5,5,5,7,1,1,3,5,7,6,7,8,1,2},
        {5,6,7,0,1,5,5,5,5,5,5,0,1,3,5,7,5,5,5,5,5,7,1,1,3,5,7,6,7,8,1,2},
        {3,6,7,0,1,2,6,6,6,6,6,6,1,2,4,6,0,6,6,6,6,6,0,2,2,4,6,0,7,8,1,2},
        {3,6,7,0,1,2,6,6,6,6,6,6,1,2,4,6,8,6,6,6,6,6,0,2,3,5,7,1,7,8,1,2},
        {0,0,0,0,1,1,1,1,1,1,1,1,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1},
    },
    { /* TYPE 10 */
        {2,4,4,5,1,1,1,1,1,1,1,1,1,1,1,4,8,1,1,1,1,1,1,1,1,3,4,6,0,2,1,1},
        {2,4,5,6,1,1,1,1,1,1,1,1,1,1,2,4,8,1,1,1,1,1,1,1,1,3,4,6,0,2,1,1},
        {1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1},
        {3,4,5,6,1,1,4,4,4,1,1,1,1,1,3,5,8,0,0,1,1,1,1,1,1,3,4,6,0,2,1,2},
        {3,4,5,6,1,1,1,4,4,1,1,1,1,1,1,4,0,1,0,3,1,1,1,1,1,3,5,5,7,1,3,2},
        {3,6,7,1,1,2,6,6,6,6,6,7,1,2,4,6,6,6,6,6,6,6,0,1,3,5,7,6,7,8,1,2},
        {5,6,7,0,1,5,5,5,5,5,5,0,1,3,5,7,5,5,5,5,5,7,1,1,3,5,7,6,7,8,1,2},
        {5,6,7,0,1,5,5,5,5,5,5,0,1,3,5,7,5,5,5,5,5,7,1,1,3,5,7,6,7,8,1,2},
        {3,6,7,0,1,2,6,6,6,6,6,6,1,2,4,6,0,6,6,6,6,6,0,2,2,4,6,0,7,8,1,2},
        {0,0,0,1,1,1,1,1,1,1,1,1,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1},
    },
};

/* Preserve the incoming stereo image for every TYPE. The earlier mono-left
 * table was inferred from captures that used a left-only stimulus, so it did
 * not establish a per-TYPE output-routing rule. */
static const uint8_t SCATTER_STEREO_COLLAPSE[SCATTER_TYPE_COUNT] = {0};

/* Per-TYPE absolute tap delays in frames at 48 kHz.
 * Measured from scatter-trace impulse analysis: each impulse in the
 * output is delayed by one of these fixed values from the input.
 * The scatter reads from fixed tap positions in the delay buffer,
 * NOT from N*step_frames back. (RECON-009 trace analysis, updated.) */
static const int SCATTER_TAP_DELAYS_48K[SCATTER_TYPE_COUNT][SCATTER_MAX_TAPS] = {
    {  696, 2697, 4698,    0,    0,    0},  /* T01: 3 taps */
    {  632, 2633, 4634,    0,    0,    0},  /* T02: 3 taps */
    {  493,  942, 4515,    0,    0,    0},  /* T03: 3 taps */
    {  665, 2667,    0,    0,    0,    0},  /* T04: 2 taps */
    {  589, 2588, 4591,    0,    0,    0},  /* T05: 3 taps */
    {  566, 2565, 4568,    0,    0,    0},  /* T06: 3 taps */
    {  706, 1707, 2707, 3707, 4707, 5707},  /* T07: 6 evenly-spaced taps */
    {  574, 1575, 2575, 3575, 4575, 5575},  /* T08: 6 evenly-spaced taps */
    {  607, 1268, 2608, 3299, 4609, 5267},  /* T09: 6 taps */
    {   89,  719, 2717, 4718,    0,    0},  /* T10: 4 taps */
};

/* Number of taps per TYPE. */
static const uint8_t SCATTER_TAP_COUNT[SCATTER_TYPE_COUNT] = {
    3, 3, 3, 2, 3, 3, 6, 6, 6, 4
};

/* Per-TYPE wet gain at max DEPTH, derived from trace impulse amplitudes.
 * The trace stimulus sends impulses at -30 dBFS (peak ~0.0316); the output
 * impulses arrive at -47 to -55 dBFS. After +15.6 dB chain-gain correction
 * (RECON-011), the true wet gain relative to the input is:
 *   wet_gain = (10^(amp_db/20)) * 10^(15.6/20) / 10^(-30/20)
 * Taps are averaged (1/n_taps) in the process loop, so wet_gain is the
 * per-tap amplitude ratio — the averaging handles energy distribution. */
static const float SCATTER_WET_GAIN_48K[SCATTER_TYPE_COUNT] = {
    0.993f,  /* T01 */
    1.193f,  /* T02 */
    1.028f,  /* T03 */
    1.093f,  /* T04 */
    1.122f,  /* T05 */
    1.033f,  /* T06 */
    0.500f,  /* T07 */
    0.396f,  /* T08 */
    1.128f,  /* T09 */
    1.110f,  /* T10 */
};

static int wrap_index(int index, int frames)
{
    while (index < 0) index += frames;
    while (index >= frames) index -= frames;
    return index;
}

int scatter_source_step(int type, int pattern_step, int speed)
{
    /* Kept for API compatibility — returns the gate value (0 or 1)
     * for the given pattern step at max DEPTH (D10). The scatter no
     * longer selects different source steps; it gates a fixed delay
     * on/off with a per-DEPTH pattern. */
    if (type < 0) type = 0;
    if (type >= SCATTER_TYPE_COUNT) type = SCATTER_TYPE_COUNT - 1;
    (void)speed;
    return SCATTER_SRC[type][SCATTER_DEPTH_COUNT - 1]
                      [(unsigned)pattern_step % SCATTER_GATE_LEN] ? 1 : 0;
}

int scatter_step_frames(const scatter_state_t *state)
{
    if (!state || state->sample_rate <= 0) return 0;
    return state->step_frames / (state->params.speed ? 2 : 1);
}

int scatter_init(scatter_state_t *state, int sample_rate)
{
    if (!state || (sample_rate != 44100 && sample_rate != 48000)) return -1;
    memset(state, 0, sizeof(*state));
    state->sample_rate = sample_rate;
    state->step_frames = sample_rate / 8;
    /* Buffer must hold the deepest replay: 8 whole SINGLE steps
     * (sample_rate/8 frames each) plus base delay (<=650), max tap
     * offset (<=4000), and a block of slack. 8 steps == sample_rate,
     * so size to sample_rate + 8192 to keep reads clear of the write
     * head. Shared-buffer rule for reuse by other effects: capacity
     * >= max_read_delay + max_block + margin, never == max_read_delay. */
    state->buffer_frames = sample_rate + 8192;
    state->buffer_l = (float *)calloc((size_t)state->buffer_frames, sizeof(float));
    state->buffer_r = (float *)calloc((size_t)state->buffer_frames, sizeof(float));
    if (!state->buffer_l || !state->buffer_r) {
        scatter_destroy(state);
        return -1;
    }
    return 0;
}

void scatter_destroy(scatter_state_t *state)
{
    if (!state) return;
    free(state->buffer_l);
    free(state->buffer_r);
    state->buffer_l = NULL;
    state->buffer_r = NULL;
}

/* Parse front-panel enum values. The Move sends option labels, so TYPE uses
 * its displayed values ("1" through "10") rather than ambiguous indices. */
static int scatter_type_from_value(const char *value, int *out)
{
    if (!value || !out) return -1;
    char *end;
    long n = strtol(value, &end, 10);
    if (*end == '\0' && end != value) {
        if (n >= 1 && n <= SCATTER_TYPE_COUNT) {
            *out = (int)n - 1;
            return 0;
        }
    }
    return -1;
}

static int scatter_depth_from_value(const char *value, int *out)
{
    if (!value || !out) return -1;
    /* Accept "0".."9" as indices, or "10","20",...,"100" as labels. */
    char *end;
    long n = strtol(value, &end, 10);
    if (*end == '\0' && end != value) {
        if (n >= 0 && n <= 9) { *out = (int)n; return 0; }
        if (n >= 10 && n <= 100 && (n % 10) == 0) {
            *out = (int)(n / 10) - 1;
            return 0;
        }
    }
    return -1;
}

static int scatter_bool_from_value(const char *value, int *out)
{
    if (!value || !out) return -1;
    if (strcmp(value, "ON") == 0 || strcmp(value, "on") == 0 ||
        strcmp(value, "1") == 0) { *out = 1; return 0; }
    if (strcmp(value, "OFF") == 0 || strcmp(value, "off") == 0 ||
        strcmp(value, "0") == 0) { *out = 0; return 0; }
    return -1;
}

static int scatter_speed_from_value(const char *value, int *out)
{
    if (!value || !out) return -1;
    if (strcmp(value, "DOUBLE") == 0 || strcmp(value, "double") == 0 ||
        strcmp(value, "1") == 0) { *out = 1; return 0; }
    if (strcmp(value, "SINGLE") == 0 || strcmp(value, "single") == 0 ||
        strcmp(value, "0") == 0) { *out = 0; return 0; }
    return -1;
}

int scatter_set_param(scatter_state_t *state, const char *key, const char *value)
{
    int parsed;
    if (!state || !key || !value) return -1;
    if (strcmp(key, "scatter_type") == 0) {
        if (scatter_type_from_value(value, &parsed) != 0) return -1;
        if (parsed < 0 || parsed >= SCATTER_TYPE_COUNT) return -1;
        state->params.type = parsed;
    } else if (strcmp(key, "scatter_depth") == 0) {
        if (scatter_depth_from_value(value, &parsed) != 0) return -1;
        if (parsed < 0 || parsed >= SCATTER_DEPTH_COUNT) return -1;
        state->params.depth = parsed;
    } else if (strcmp(key, "scatter_enabled") == 0) {
        if (scatter_bool_from_value(value, &parsed) != 0) return -1;
        state->params.enabled = parsed;
    } else if (strcmp(key, "scatter_speed") == 0) {
        if (scatter_speed_from_value(value, &parsed) != 0) return -1;
        state->params.speed = parsed;
    } else {
        return -1;
    }
    return 0;
}

int scatter_set_param_index(scatter_state_t *state, const char *key, int value)
{
    if (!state || !key) return -1;
    if (strcmp(key, "scatter_type") == 0) {
        if (value < 0 || value >= SCATTER_TYPE_COUNT) return -1;
        state->params.type = value;
    } else if (strcmp(key, "scatter_depth") == 0) {
        if (value < 0 || value >= SCATTER_DEPTH_COUNT) return -1;
        state->params.depth = value;
    } else if (strcmp(key, "scatter_enabled") == 0) {
        if (value < 0 || value > 1) return -1;
        state->params.enabled = value;
    } else if (strcmp(key, "scatter_speed") == 0) {
        if (value < 0 || value > 1) return -1;
        state->params.speed = value;
    } else {
        return -1;
    }
    return 0;
}

int scatter_get_param(const scatter_state_t *state, const char *key, int *value)
{
    if (!state || !key || !value) return -1;
    if (strcmp(key, "scatter_type") == 0) *value = state->params.type;
    else if (strcmp(key, "scatter_depth") == 0) *value = state->params.depth;
    else if (strcmp(key, "scatter_enabled") == 0) *value = state->params.enabled;
    else if (strcmp(key, "scatter_speed") == 0) *value = state->params.speed;
    else return -1;
    return 0;
}

void scatter_process(scatter_state_t *state, int16_t *audio, int frames)
{
    if (!state || !state->buffer_l || !state->buffer_r || !audio || frames <= 0)
        return;

    int type = state->params.type;
    if (type < 0) type = 0;
    if (type >= SCATTER_TYPE_COUNT) type = SCATTER_TYPE_COUNT - 1;

    int tap_count = SCATTER_TAP_COUNT[type];
    int n_taps = tap_count > SCATTER_MAX_TAPS ? SCATTER_MAX_TAPS : tap_count;

    /* Rate-scale the tap delays from 48 kHz. */
    float rate_scale = (float)state->sample_rate / 48000.0f;
    int tap_delays[SCATTER_MAX_TAPS];
    for (int i = 0; i < SCATTER_MAX_TAPS; ++i)
        tap_delays[i] = (int)(SCATTER_TAP_DELAYS_48K[type][i] * rate_scale);

    /* Wet gain per TYPE, measured from trace impulse amplitudes
     * (RECON-009). DEPTH scales the wet/dry crossfade. At max DEPTH
     * the hardware still retains ~30% dry (the output is not fully wet).
     * This matches the reference RMS levels: 0.007-0.012 vs 0.0316
     * input = -8 to -13 dB, consistent with 30% dry + wet. */
    float depth_frac = (float)(state->params.depth + 1) / 10.0f;
    float wet_gain = SCATTER_WET_GAIN_48K[type] * depth_frac;
    float dry_bleed = (1.0f - depth_frac) + 0.3f * depth_frac;

    int step_frames = scatter_step_frames(state);
    int collapse = SCATTER_STEREO_COLLAPSE[type];

    for (int frame = 0; frame < frames; ++frame) {
        float input_l = esspee_i16_to_float(audio[frame * 2]);
        float input_r = esspee_i16_to_float(audio[frame * 2 + 1]);
        float output_l = input_l;
        float output_r = input_r;

        state->buffer_l[state->write_index] = input_l;
        state->buffer_r[state->write_index] = collapse ? 0.0f : input_r;

        if (state->params.enabled && step_frames > 0) {
            int pattern_step = (int)(state->rendered_frames / step_frames);
            int src = SCATTER_SRC[type][state->params.depth]
                                 [(unsigned)pattern_step % SCATTER_GATE_LEN];

            if (src) {
                /* Wet: read from fixed per-TYPE tap delays.
                 * The SCATTER_SRC value (>0 = gate on) selects wet; the
                 * actual delay positions are the measured fixed taps,
                 * not src*step_frames. (RECON-009 trace analysis.)
                 * Taps are averaged (1/n_taps) to prevent energy scaling
                 * with tap count for correlated signals. wet_gain is
                 * scaled by n_taps so per-impulse amplitude matches the
                 * trace measurement. */
                float wet_l = 0.0f;
                float wet_r = 0.0f;
                for (int tap = 0; tap < n_taps; ++tap) {
                    int delay = tap_delays[tap];
                    if (delay <= 0) continue;
                    int read_index = wrap_index(state->write_index - delay,
                                                state->buffer_frames);
                    wet_l += state->buffer_l[read_index];
                    if (!collapse)
                        wet_r += state->buffer_r[read_index];
                }
                float tap_scale = 1.0f / (float)n_taps;
                wet_l *= tap_scale;
                wet_r *= tap_scale;
                /* Hardware substitutes the step content outright; DEPTH
                 * selects the pattern density (RECON-012), and the wet
                 * replaces the dry on replaced steps. Keep a small dry
                 * bleed at low DEPTH for the crossfade the hardware
                 * shows at pattern boundaries. */
                output_l = input_l * dry_bleed + wet_l * wet_gain;
                if (!collapse)
                    output_r = input_r * dry_bleed + wet_r * wet_gain;
                else
                    output_r = 0.0f;
            } else {
                /* Dry step: at max DEPTH the hardware attenuates dry
                 * even on gate-off steps. At low DEPTH, dry passes at
                 * unity. Crossfade with depth_frac. */
                output_l = input_l * dry_bleed;
                output_r = collapse ? 0.0f : input_r * dry_bleed;
            }
        }

        audio[frame * 2] = esspee_float_to_i16(output_l);
        audio[frame * 2 + 1] = esspee_float_to_i16(output_r);
        if (++state->write_index >= state->buffer_frames) state->write_index = 0;
        ++state->rendered_frames;
    }
}
