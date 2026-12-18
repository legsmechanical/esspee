#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* Clean-room validation probe: including the original source keeps
 * kdm_process_sample() private in production while allowing float-domain
 * observation before the runtime int16 conversion. */
#include "../src/dsp/ko_da_ma.c"

#define WINDOW 256
#define PI_D 3.14159265358979323846

typedef struct {
    double db[3];
    double tap1_energy;
    double tap2_energy;
} metric_t;

static void band_energy(const float *samples, double energy[3])
{
    memset(energy, 0, sizeof(double) * 3);
    for (int bin = 1; bin <= 106; ++bin) {
        double real = 0.0;
        double imaginary = 0.0;
        double frequency = (double)bin * 48000.0 / WINDOW;
        int band = frequency < 500.0 ? 0 : frequency < 4000.0 ? 1 : 2;
        for (int n = 0; n < WINDOW; ++n) {
            double hann = 0.5 - 0.5 * cos(2.0 * PI_D * n / (WINDOW - 1));
            double phase = 2.0 * PI_D * bin * n / WINDOW;
            double sample = samples[n] * hann;
            real += sample * cos(phase);
            imaginary -= sample * sin(phase);
        }
        energy[band] += real * real + imaginary * imaginary;
    }
}

static metric_t measure(int l_damp, int h_damp)
{
    const int delay = 3982;
    float tap1[WINDOW] = {0};
    float tap2[WINDOW] = {0};
    double energy1[3];
    double energy2[3];
    metric_t result = {{0}, 0, 0};
    kdm_state_t state;
    assert(kdm_init(&state, 48000) == 0);
    assert(kdm_set_param(&state, "time", "0") == 0);
    assert(kdm_set_param(&state, "feedback", "32") == 0);
    assert(kdm_set_param(&state, "send", "127") == 0);
    {
        char value[8];
        snprintf(value, sizeof(value), "%d", l_damp);
        assert(kdm_set_param(&state, "l_damp", value) == 0);
        snprintf(value, sizeof(value), "%d", h_damp);
        assert(kdm_set_param(&state, "h_damp", value) == 0);
    }
    for (int i = 0; i < 4096; ++i) {
        float left, right;
        kdm_process_sample(&state, 0.0f, 0.0f, &left, &right);
    }
    for (int position = 0; position <= delay * 2 + WINDOW / 2; ++position) {
        float input = position == 0 ? 260.0f / 32768.0f : 0.0f;
        float left, right;
        int index1 = position - (delay - WINDOW / 2);
        int index2 = position - (delay * 2 - WINDOW / 2);
        kdm_process_sample(&state, input, input, &left, &right);
        if (index1 >= 0 && index1 < WINDOW) tap1[index1] = left;
        if (index2 >= 0 && index2 < WINDOW) tap2[index2] = left;
    }
    band_energy(tap1, energy1);
    band_energy(tap2, energy2);
    for (int band = 0; band < 3; ++band) {
        assert(energy1[band] > 0.0);
        assert(energy2[band] > 0.0);
        result.db[band] = 10.0 * log10(energy2[band] / energy1[band]);
        assert(isfinite(result.db[band]));
        result.tap1_energy += energy1[band];
        result.tap2_energy += energy2[band];
    }
    kdm_destroy(&state);
    return result;
}

static void full_spectral_diagnostics(double *h_rms, double *l_rms,
                                      double *h_maximum, double *l_maximum)
{
    static const double expected_h[128][3] = {
#include "fixtures/kdm_h_damp_spectral.inc"
    };
    static const double expected_l[78][3] = {
#include "fixtures/kdm_l_damp_spectral.inc"
    };
    *h_rms = 0.0;
    *l_rms = 0.0;
    *h_maximum = 0.0;
    *l_maximum = 0.0;
    for (int raw = 0; raw < 128; ++raw) {
        metric_t actual = measure(0, raw);
        for (int band = 0; band < 3; ++band) {
            double delta = fabs(actual.db[band] - expected_h[raw][band]);
            *h_rms += delta * delta;
            if (delta > *h_maximum) *h_maximum = delta;
        }
    }
    for (int raw = 50; raw < 128; ++raw) {
        metric_t actual = measure(raw, 127);
        for (int band = 0; band < 3; ++band) {
            double delta = fabs(actual.db[band] - expected_l[raw - 50][band]);
            *l_rms += delta * delta;
            if (delta > *l_maximum) *l_maximum = delta;
        }
    }
    *h_rms = sqrt(*h_rms / (128.0 * 3.0));
    *l_rms = sqrt(*l_rms / (78.0 * 3.0));
}

static void print_comparison(const char *control, int raw,
                             const double expected[3], metric_t actual)
{
    printf("%s raw %3d measured=[%8.3f %8.3f %8.3f] "
           "implementation=[%8.3f %8.3f %8.3f] delta=[%8.3f %8.3f %8.3f]\n",
           control, raw,
           expected[0], expected[1], expected[2],
           actual.db[0], actual.db[1], actual.db[2],
           actual.db[0] - expected[0], actual.db[1] - expected[1],
           actual.db[2] - expected[2]);
}

static void assert_engineering_fit(const double expected[3], metric_t actual)
{
    /* This 3.2 dB acceptance band is an implementation regression bound, not a
     * claim about hardware variance (which the sanitized spec does not set). */
    for (int band = 0; band < 3; ++band)
        assert(fabs(actual.db[band] - expected[band]) <= 3.2);
}

int main(void)
{
    static const int h_raw[] = {0, 64, 127};
    static const double h_expected[][3] = {
        {-6.770122503, -17.050420655, -23.041176404},
        {-3.286873904, -13.805045278, -20.600111716},
        {-0.930649828, -11.411861060, -11.545957092}
    };
    static const int l_raw[] = {50, 64, 96, 127};
    static const double l_expected[][3] = {
        {-1.981627108, -10.715642395, -11.721521952},
        {-1.918731835, -11.679572361, -11.489585239},
        {-1.572252327, -11.708511483, -11.531534609},
        {-2.012950451, -11.646027993, -11.324569281}
    };
    metric_t h_metrics[3];

    {
        kdm_state_t rate48;
        kdm_state_t rate44;
        assert(kdm_init(&rate48, 48000) == 0);
        assert(kdm_init(&rate44, 44100) == 0);
        assert(rate48.delay_buffer_frames == 288001);
        assert(rate44.delay_buffer_frames == 264601);
        assert(rate48.delay_fade_frames == 960);
        assert(rate44.delay_fade_frames == 882);
        assert(fabsf(rate48.smooth_coefficient - 1.0f / 480.0f) < 1.0e-9f);
        assert(fabsf(rate44.smooth_coefficient - 1.0f / 441.0f) < 1.0e-9f);
        assert(kdm_delay_frames_for_raw(127, 44100) == 117569);
        assert(kdm_right_delay_frames(0, 64, 44100) == 1835);
        assert(fabs(log1p(-(double)rate48.damping_alpha) * 48000.0 -
                    log1p(-(double)rate44.damping_alpha) * 44100.0) < 1.0e-2);
        kdm_destroy(&rate48);
        kdm_destroy(&rate44);
        assert(kdm_init(&rate44, 32000) == -1);
    }

    for (int i = 0; i < 3; ++i) {
        h_metrics[i] = measure(0, h_raw[i]);
        assert(h_metrics[i].tap2_energy > 0.0);
        print_comparison("H DAMP", h_raw[i], h_expected[i], h_metrics[i]);
        assert_engineering_fit(h_expected[i], h_metrics[i]);
    }
    /* Spec-faithful directional assertion: lower H DAMP loses more high-band
     * energy per repeat than raw 127. Exact coefficients remain unestablished. */
    assert(h_metrics[0].db[2] < h_metrics[2].db[2]);

    for (int i = 0; i < 4; ++i) {
        metric_t actual = measure(l_raw[i], 127);
        assert(actual.tap2_energy > 0.0);
        print_comparison("L DAMP", l_raw[i], l_expected[i], actual);
        assert_engineering_fit(l_expected[i], actual);
    }
    {
        double h_rms;
        double l_rms;
        double h_maximum;
        double l_maximum;
        full_spectral_diagnostics(&h_rms, &l_rms, &h_maximum, &l_maximum);
        printf("Full mapped H/L DAMP RMS spectral delta: %.3f / %.3f dB; "
               "maximum: %.3f / %.3f dB\n",
               h_rms, l_rms, h_maximum, l_maximum);
        assert(h_rms <= 2.0);
        assert(l_rms <= 2.0);
        assert(h_maximum <= 6.3);
        assert(l_maximum <= 3.2);
    }
    puts("Ko-Da-Ma float-domain spectral vectors evaluable");
    return 0;
}
