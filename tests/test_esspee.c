#include <assert.h>
#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host/audio_fx_api_v2.h"
#include "esspee_dsp.h"

#define BLOCK_FRAMES 128

static const int EXPECTED_FEEDBACK_CANDIDATES[128] = {
    2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,
    2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,
    2,2,2,2,2,2,2,2,2,3,3,2,2,3,3,3,
    3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,
    3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,
    3,3,3,4,4,3,3,4,4,4,4,4,4,4,4,4,
    4,4,4,5,5,6,5,5,5,6,6,6,6,7,6,7,
    7,7,7,7,8,7,8,11,9,12,12,12,12,12,16,19
};

static const int EXPECTED_SEND_SAMPLES[128] = {
    0,0,0,0,0,0,0,0,0,0,7,8,9,9,10,11,
    12,12,13,14,15,15,16,17,18,19,19,20,21,22,22,23,
    24,25,25,26,27,28,28,29,30,31,31,32,33,34,34,35,
    36,37,38,38,39,40,41,41,42,43,44,44,45,46,47,47,
    48,49,50,50,51,52,53,53,54,55,56,57,57,58,59,60,
    60,61,62,63,63,64,65,66,66,67,68,69,69,70,71,72,
    72,73,74,75,76,76,77,78,79,79,80,81,82,82,83,84,
    85,85,86,87,88,88,89,90,91,91,92,93,94,95,95,96
};

static void expect_param(audio_fx_api_v2_t *api, void *instance,
                         const char *key, const char *expected)
{
    char value[512];
    int written = api->get_param(instance, key, value, sizeof(value));
    assert(written == (int)strlen(expected));
    assert(strcmp(value, expected) == 0);
}

static void set_raw(audio_fx_api_v2_t *api, void *instance,
                    const char *key, int raw)
{
    char value[16];
    snprintf(value, sizeof(value), "%d", raw);
    api->set_param(instance, key, value);
}

static void render_silence(audio_fx_api_v2_t *api, void *instance, int frames)
{
    int16_t block[BLOCK_FRAMES * 2];
    while (frames > 0) {
        int count = frames < BLOCK_FRAMES ? frames : BLOCK_FRAMES;
        memset(block, 0, sizeof(block));
        api->process_block(instance, block, count);
        frames -= count;
    }
}

static void configure_vector(audio_fx_api_v2_t *api, void *instance,
                             int time, int feedback, int send,
                             int l_damp, int h_damp, int mode)
{
    set_raw(api, instance, "time", time);
    set_raw(api, instance, "feedback", feedback);
    set_raw(api, instance, "send", send);
    set_raw(api, instance, "l_damp", l_damp);
    set_raw(api, instance, "h_damp", h_damp);
    set_raw(api, instance, "mode", mode);
    render_silence(api, instance, 4096);
}

static void first_taps(audio_fx_api_v2_t *api, void *instance, int limit,
                       int left_input, int right_input, int threshold,
                       int *left_frame, int *right_frame,
                       int *left_level, int *right_level)
{
    int16_t block[BLOCK_FRAMES * 2];
    int position = 0;
    *left_frame = -1;
    *right_frame = -1;
    *left_level = 0;
    *right_level = 0;
    while (position < limit && (*left_frame < 0 || *right_frame < 0)) {
        int count = limit - position < BLOCK_FRAMES ? limit - position : BLOCK_FRAMES;
        memset(block, 0, sizeof(block));
        if (position == 0) {
            block[0] = (int16_t)left_input;
            block[1] = (int16_t)right_input;
        }
        api->process_block(instance, block, count);
        for (int i = 0; i < count; ++i) {
            int absolute = position + i;
            int l = abs((int)block[i * 2]);
            int r = abs((int)block[i * 2 + 1]);
            if (absolute > 0 && *left_frame < 0 && l > threshold) {
                *left_frame = absolute;
                *left_level = l;
            }
            if (absolute > 0 && *right_frame < 0 && r > threshold) {
                *right_frame = absolute;
                *right_level = r;
            }
        }
        position += count;
    }
}

static int burst_energy_at_second_repeat(audio_fx_api_v2_t *api, void *instance,
                                         int delay)
{
    int16_t block[BLOCK_FRAMES * 2];
    int position = 0;
    long long energy = 0;
    int limit = delay * 2 + 128;
    while (position < limit) {
        int count = limit - position < BLOCK_FRAMES ? limit - position : BLOCK_FRAMES;
        memset(block, 0, sizeof(block));
        for (int i = 0; i < count; ++i) {
            int absolute = position + i;
            if (absolute < 64) {
                int16_t sample = (absolute & 1) ? -12000 : 12000;
                block[i * 2] = sample;
                block[i * 2 + 1] = sample;
            }
        }
        api->process_block(instance, block, count);
        for (int i = 0; i < count; ++i) {
            int absolute = position + i;
            if (absolute >= delay * 2 && absolute < delay * 2 + 64)
                energy += llabs((long long)block[i * 2]);
        }
        position += count;
    }
    return energy > INT32_MAX ? INT32_MAX : (int)energy;
}

static int count_detectable_candidates(audio_fx_api_v2_t *api, void *instance,
                                       int delay, int maximum_candidates)
{
    int16_t block[BLOCK_FRAMES * 2];
    int position = 0;
    int limit = delay * maximum_candidates + 1;
    int count = 0;
    while (position < limit) {
        int frames = limit - position < BLOCK_FRAMES ? limit - position : BLOCK_FRAMES;
        memset(block, 0, sizeof(block));
        if (position == 0) {
            block[0] = 260;
            block[1] = 260;
        }
        api->process_block(instance, block, frames);
        for (int i = 0; i < frames; ++i) {
            int absolute = position + i;
            if (absolute > 0 && absolute % delay == 0 && block[i * 2] != 0)
                ++count;
        }
        position += frames;
    }
    return count;
}

int main(int argc, char **argv)
{
    static const char *time_labels[] = {
        "1/32", "1/16T", "1/32D", "1/16",
        "1/8T", "1/16D", "1/8", "1/4T",
        "1/8D", "1/4", "1/2T", "1/4D",
        "1/2", "1/1T", "1/2D", "1/1"
    };
    static const int time_delays[] = {
        3982, 5326, 5998, 7966,
        10654, 11998, 15982, 21310,
        23998, 31966, 42622, 47998,
        63982, 85294, 95998, 127966
    };
    static const int time_index[] = {0, 4, 8, 12, 15};
    static const int time_frames[] = {3982, 10654, 23998, 63982, 127966};
    void *library;
    audio_fx_init_v2_fn init;
    audio_fx_api_v2_t *api;
    host_api_v1_t host = {0};
    void *instance;
    void *second;
    char tiny[2] = {'x', '\0'};

    assert(argc == 2);
    library = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!library) {
        fprintf(stderr, "dlopen: %s\n", dlerror());
        return 1;
    }
    *(void **)(&init) = dlsym(library, AUDIO_FX_INIT_V2_SYMBOL);
    assert(init != NULL);
    host.api_version = MOVE_PLUGIN_API_VERSION;
    host.frames_per_block = BLOCK_FRAMES;
    assert(init(NULL) == NULL);
    host.sample_rate = 32000;
    assert(init(&host) == NULL);
    host.sample_rate = ESSPEE_SAMPLE_RATE;
    api = init(&host);
    assert(api && api->api_version == AUDIO_FX_API_VERSION_2);
    assert(api->create_instance && api->destroy_instance && api->process_block);
    assert(api->set_param && api->get_param && api->on_midi == NULL);

    instance = api->create_instance(".", NULL);
    second = api->create_instance(".",
        "{\"effect\":\"ko-da-ma\",\"time\":32,\"feedback\":64,"
        "\"send\":10,\"l_damp\":50,\"h_damp\":0,\"mode\":64}");
    assert(instance && second && instance != second);
    expect_param(api, instance, "name", "Esspee");
    expect_param(api, instance, "effect", "ko-da-ma");
    expect_param(api, instance, "effect_index", "0");
    expect_param(api, instance, "effect_count", "4");
    expect_param(api, instance, "effect_available", "1");
    expect_param(api, instance, "status", "available");
    expect_param(api, instance, "sample_rate", "48000");
    {
        char chain_params[4096];
        int written = api->get_param(instance, "chain_params", chain_params,
                                     sizeof(chain_params));
        assert(written > 0);
        assert(strstr(chain_params, "\"options\":[\"SINGLE\",\"PAN\"]"));
        assert(strstr(chain_params, "\"key\":\"time\""));
        assert(strstr(chain_params, "\"key\":\"scatter_type\"") == NULL);
    }
    expect_param(api, instance, "state",
        "{\"effect\":\"ko-da-ma\",\"time\":\"1/32\",\"feedback\":0,"
        "\"send\":127,\"l_damp\":0,\"h_damp\":127,\"mode\":0}");
    expect_param(api, instance, "time_label", "1/32");
    /* Legacy numeric TIME values above the enum range retain raw 0-127
     * meaning. Numeric 0-15 is the current enum index representation. */
    expect_param(api, second, "time", "4");
    expect_param(api, second, "time_label", "1/8T");
    expect_param(api, second, "feedback", "64");
    expect_param(api, second, "send", "10");
    expect_param(api, second, "l_damp", "50");
    expect_param(api, second, "h_damp", "0");
    expect_param(api, second, "mode", "1");

    /* Scatter public controls use the official documented UI values. */
    api->set_param(instance, "effect", "scatter");
    expect_param(api, instance, "effect", "scatter");
    expect_param(api, instance, "effect_name", "Scatter");
    expect_param(api, instance, "scatter_type", "0");
    expect_param(api, instance, "scatter_depth", "0");
    expect_param(api, instance, "scatter_enabled", "0");
    expect_param(api, instance, "scatter_speed", "0");
    api->set_param(instance, "scatter_type", "10");
    api->set_param(instance, "scatter_depth", "9");
    api->set_param(instance, "scatter_enabled", "1");
    api->set_param(instance, "scatter_speed", "1");
    expect_param(api, instance, "scatter_type", "9");
    expect_param(api, instance, "scatter_depth", "9");
    expect_param(api, instance, "scatter_enabled", "1");
    expect_param(api, instance, "scatter_speed", "1");
    expect_param(api, instance, "effect_index", "1");
    {
        char chain_params[2048];
        int written = api->get_param(instance, "chain_params", chain_params,
                                     sizeof(chain_params));
        assert(written > 0);
        assert(strstr(chain_params, "\"key\":\"scatter_type\""));
        assert(strstr(chain_params, "\"key\":\"scatter_depth\""));
        assert(strstr(chain_params, "\"key\":\"scatter_enabled\""));
        assert(strstr(chain_params, "\"key\":\"scatter_speed\""));
        assert(strstr(chain_params, "\"key\":\"time\"") == NULL);
        assert(strstr(chain_params, "\"key\":\"feedback\"") == NULL);
    }
    expect_param(api, instance, "ui_hierarchy",
        "{\"modes\":null,\"levels\":{\"root\":{\"name\":\"Scatter\","
        "\"list_param\":\"effect_index\",\"count_param\":\"effect_count\","
        "\"name_param\":\"effect_name\",\"children\":null,"
        "\"knobs\":[\"scatter_type\",\"scatter_depth\","
        "\"scatter_enabled\",\"scatter_speed\"],"
        "\"params\":[\"scatter_type\",\"scatter_depth\","
        "\"scatter_enabled\",\"scatter_speed\"]}}}");
    expect_param(api, instance, "state",
        "{\"effect\":\"scatter\",\"scatter_type\":9,\"scatter_depth\":9,"
        "\"scatter_enabled\":1,\"scatter_speed\":1}");
    /* State uses serialized zero-based indices, distinct from the Move's
     * front-panel TYPE labels. */
    api->set_param(instance, "state",
        "{\"effect\":\"scatter\",\"scatter_type\":6,\"scatter_depth\":4,"
        "\"scatter_enabled\":1,\"scatter_speed\":0}");
    expect_param(api, instance, "scatter_type", "6");
    expect_param(api, instance, "scatter_depth", "4");
    expect_param(api, instance, "scatter_enabled", "1");
    expect_param(api, instance, "scatter_speed", "0");
    {
        /* Scatter must preserve stereo for every TYPE. */
        int16_t direct[2] = {12000, -12000};
        api->set_param(instance, "scatter_type", "1");
        api->process_block(instance, direct, 1);
        assert(direct[1] != 0);
        api->set_param(instance, "scatter_type", "10");
    }
    api->set_param(instance, "effect", "ko-da-ma");
    api->set_param(instance, "effect_index", "0");
    expect_param(api, instance, "effect", "ko-da-ma");
    api->set_param(instance, "effect_index", "1");
    expect_param(api, instance, "effect", "scatter");
    api->set_param(instance, "effect_index", "0");
    api->set_param(instance, "mode", "1");
    expect_param(api, instance, "mode", "1");
    api->set_param(instance, "mode", "0");
    expect_param(api, instance, "mode", "0");
    assert(api->get_param(instance, "ui_hierarchy", tiny, sizeof(tiny)) == -1);
    assert(tiny[0] == 'x');
    expect_param(api, instance, "ui_hierarchy",
        "{\"modes\":null,\"levels\":{\"root\":{\"name\":\"Ko-Da-Ma\","
        "\"list_param\":\"effect_index\",\"count_param\":\"effect_count\","
        "\"name_param\":\"effect_name\",\"children\":null,"
        "\"knobs\":[\"time\",\"feedback\",\"send\",\"l_damp\","
        "\"h_damp\",\"mode\"],"
        "\"params\":[\"time\",\"feedback\",\"send\",\"l_damp\","
        "\"h_damp\",\"mode\"]}}}");

    /* Raw ABI values clamp safely and malformed values retain current state. */
    api->set_param(instance, "feedback", "999");
    expect_param(api, instance, "feedback", "127");
    api->set_param(instance, "feedback", "-999");
    expect_param(api, instance, "feedback", "0");
    api->set_param(instance, "feedback", "nan");
    expect_param(api, instance, "feedback", "0");

    /* Public TIME is a 16-value string enum. The host sends enum indices, and
     * direct callers may send the displayed SP-404MKII division strings. */
    for (int index = 0; index < 16; ++index) {
        char expected_index[8];
        int left, right, left_level, right_level;
        void *candidate = api->create_instance(".", NULL);
        assert(candidate);
        snprintf(expected_index, sizeof(expected_index), "%d", index);
        api->set_param(candidate, "time", time_labels[index]);
        expect_param(api, candidate, "time", expected_index);
        expect_param(api, candidate, "time_label", time_labels[index]);
        render_silence(api, candidate, 4096);
        first_taps(api, candidate, time_delays[index] + 256,
                   INT16_MAX, INT16_MAX, 100, &left, &right,
                   &left_level, &right_level);
        assert(left == time_delays[index]);
        assert(right == time_delays[index]);
        api->destroy_instance(candidate);
    }

    api->set_param(instance, "time", "9");
    expect_param(api, instance, "time", "9");
    expect_param(api, instance, "time_label", "1/4");
    api->set_param(instance, "time", "16");
    expect_param(api, instance, "time", "9");
    api->set_param(instance, "state", "{\"time\":9}");
    expect_param(api, instance, "time", "9");
    expect_param(api, instance, "time_label", "1/4");

    /* Sanitized TIME representative vectors: integer first-tap timing. */
    for (size_t i = 0; i < sizeof(time_index) / sizeof(time_index[0]); ++i) {
        int left, right, left_level, right_level;
        void *candidate = api->create_instance(".", NULL);
        assert(candidate);
        configure_vector(api, candidate, time_index[i], 0, 127, 0, 127, 0);
        first_taps(api, candidate, time_frames[i] + 256,
                   INT16_MAX, INT16_MAX, 100, &left, &right,
                   &left_level, &right_level);
        assert(left == time_frames[i]);
        assert(right == time_frames[i]);
        api->destroy_instance(candidate);
    }

    /* Sanitized MODE boundary vectors at TIME raw 0. */
    for (int mode = 63; mode <= 64; ++mode) {
        int left, right, left_level, right_level;
        void *candidate = api->create_instance(".", NULL);
        configure_vector(api, candidate, 0, 0, 127, 0, 127, mode);
        first_taps(api, candidate, 4300, INT16_MAX, INT16_MAX, 100,
                   &left, &right, &left_level, &right_level);
        assert(left == 3982);
        assert(right == (mode == 63 ? 3982 : 1997));
        api->destroy_instance(candidate);
    }

    /* Topology vector: dry stays on the excited side; delayed mono send
     * returns on both sides. */
    {
        int left, right, left_level, right_level;
        int16_t direct[2] = {INT16_MAX, 0};
        void *candidate = api->create_instance(".", NULL);
        configure_vector(api, candidate, 0, 0, 127, 0, 127, 0);
        api->process_block(candidate, direct, 1);
        assert(direct[0] == INT16_MAX && direct[1] == 0);
        api->destroy_instance(candidate);

        candidate = api->create_instance(".", NULL);
        configure_vector(api, candidate, 0, 0, 127, 0, 127, 0);
        first_taps(api, candidate, 4300, INT16_MAX, 0, 100,
                   &left, &right, &left_level, &right_level);
        assert(left == 3982 && right == 3982);
        assert(left_level > 0 && right_level > 0);
        api->destroy_instance(candidate);
    }

    /* Exhaustive sanitized -42 dBFS SEND mapping. Rows 0-9 had no detected
     * tap; all 118 numeric rows are checked at integer-sample resolution. */
    {
        for (int raw = 0; raw < 128; ++raw) {
            int left, right, left_level, right_level;
            void *candidate = api->create_instance(".", NULL);
            configure_vector(api, candidate, 0, 0, raw, 0, 127, 0);
            first_taps(api, candidate, 4300, 260, 260, 0,
                       &left, &right, &left_level, &right_level);
            if (raw < 10) {
                assert(left == -1 && right == -1);
            } else {
                assert(left == 3982 && right == 3982);
                assert(left_level == EXPECTED_SEND_SAMPLES[raw]);
                assert(right_level == EXPECTED_SEND_SAMPLES[raw]);
                assert(isfinite(20.0 * log10((double)left_level / 32768.0)));
            }
            api->destroy_instance(candidate);
        }
        puts("SEND exhaustive rows: 10 below-detection + 118 numeric matched");
    }

    /* All 128 sanitized candidate-count medians at -42 dBFS, TIME raw 0. */
    {
        for (int raw = 0; raw < 128; ++raw) {
            void *candidate = api->create_instance(".", NULL);
            int actual_count;
            configure_vector(api, candidate, 0, raw, 127, 0, 127, 0);
            actual_count = count_detectable_candidates(api, candidate, 3982, 21);
            assert(actual_count == EXPECTED_FEEDBACK_CANDIDATES[raw]);
            api->destroy_instance(candidate);
        }
        puts("FEEDBACK exhaustive rows: 128 candidate-count medians matched");
    }

    /* H DAMP spectral examples establish stronger high-band loss at raw 0
     * than raw 127. This qualitative vector avoids claiming measured filter
     * coefficients or universal dB tolerances. */
    {
        int energy[2];
        for (int i = 0; i < 2; ++i) {
            void *candidate = api->create_instance(".", NULL);
            configure_vector(api, candidate, 0, 127, 127, 0,
                             i == 0 ? 0 : 127, 0);
            energy[i] = burst_energy_at_second_repeat(api, candidate, 3982);
            api->destroy_instance(candidate);
        }
        assert(energy[0] < energy[1]);
    }

    /* Continuous processing retains a stable feedback tail through silence. */
    {
        int16_t block[BLOCK_FRAMES * 2] = {0};
        long long tail_energy = 0;
        void *candidate = api->create_instance(".", NULL);
        configure_vector(api, candidate, 0, 127, 127, 0, 127, 0);
        block[0] = INT16_MAX;
        block[1] = INT16_MAX;
        api->process_block(candidate, block, BLOCK_FRAMES);
        for (int rendered = BLOCK_FRAMES; rendered < 8500; rendered += BLOCK_FRAMES) {
            memset(block, 0, sizeof(block));
            api->process_block(candidate, block, BLOCK_FRAMES);
            if (rendered >= 7800)
                for (size_t i = 0; i < sizeof(block) / sizeof(block[0]); ++i)
                    tail_energy += llabs((long long)block[i]);
        }
        assert(tail_energy > 0);
        api->destroy_instance(candidate);
    }

    assert(esspee_float_to_i16(-2.0f) == INT16_MIN);
    assert(esspee_float_to_i16(2.0f) == INT16_MAX);
    assert(esspee_float_to_i16(NAN) == 0);
    for (int sample = INT16_MIN; sample <= INT16_MAX; ++sample)
        assert(esspee_float_to_i16(esspee_i16_to_float((int16_t)sample)) == sample);

    api->process_block(NULL, NULL, 0);
    api->destroy_instance(instance);
    api->destroy_instance(second);
    api->destroy_instance(NULL);

    /* Public Schwung host rate: canonical measured delays are rounded to the
     * nearest 44.1 kHz host frame after conversion through seconds. */
    {
        static const int expected_44100[] = {3658, 9788, 22048, 58783, 117569};
        host.sample_rate = 44100;
        api = init(&host);
        assert(api != NULL);
        instance = api->create_instance(".", NULL);
        assert(instance != NULL);
        expect_param(api, instance, "sample_rate", "44100");
        api->destroy_instance(instance);

        for (size_t i = 0; i < sizeof(time_index) / sizeof(time_index[0]); ++i) {
            int left, right, left_level, right_level;
            void *candidate = api->create_instance(".", NULL);
            assert(candidate != NULL);
            configure_vector(api, candidate, time_index[i], 0, 127, 0, 127, 0);
            first_taps(api, candidate, expected_44100[i] + 256,
                       INT16_MAX, INT16_MAX, 100, &left, &right,
                       &left_level, &right_level);
            assert(left == expected_44100[i]);
            assert(right == expected_44100[i]);
            api->destroy_instance(candidate);
        }

        for (int mode = 63; mode <= 64; ++mode) {
            int left, right, left_level, right_level;
            void *candidate = api->create_instance(".", NULL);
            configure_vector(api, candidate, 0, 0, 127, 0, 127, mode);
            first_taps(api, candidate, 4000, INT16_MAX, INT16_MAX, 100,
                       &left, &right, &left_level, &right_level);
            assert(left == 3658);
            assert(right == (mode == 63 ? 3658 : 1835));
            api->destroy_instance(candidate);
        }

        instance = api->create_instance(".",
            "{\"effect\":\"ko-da-ma\",\"time\":127,\"feedback\":127,"
            "\"send\":127,\"l_damp\":0,\"h_damp\":127,\"mode\":0}");
        assert(instance != NULL);
        expect_param(api, instance, "sample_rate", "44100");
        expect_param(api, instance, "time", "15");
        expect_param(api, instance, "time_label", "1/1");
        expect_param(api, instance, "feedback", "127");
        api->destroy_instance(instance);

        instance = api->create_instance(".", NULL);
        configure_vector(api, instance, 0, 127, 127, 0, 127, 0);
        assert(count_detectable_candidates(api, instance, 3658, 21) >= 15);
        api->destroy_instance(instance);
        puts("44.1 kHz scaled TIME/MODE/max-buffer/state/tail tests passed");
    }
    dlclose(library);
    puts("Esspee Ko-Da-Ma ABI, DSP, and sanitized-vector tests passed");
    return 0;
}
