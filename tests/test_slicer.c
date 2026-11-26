/* Approved SLICER-MEASURED-001 table, control, DSP, and ABI regressions. */

#include "slicer.h"
#include "host/plugin_api_v1.h"
#include "host/audio_fx_api_v2.h"

#include <assert.h>
#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void close_enough(float actual, float expected, float tolerance)
{
    if (fabsf(actual - expected) > tolerance) {
        fprintf(stderr, "expected %.9f, got %.9f\n", expected, actual);
        assert(0);
    }
}

static void set_direct(slicer_state_t *state, const char *key, int raw)
{
    char value[16];
    (void)snprintf(value, sizeof(value), "%d", raw);
    assert(slicer_set_param(state, key, value) == 0);
}

static double rms(const int16_t *audio, int samples)
{
    double sum = 0.0;
    for (int i = 0; i < samples; ++i) {
        double value = (double)audio[i];
        sum += value * value;
    }
    return sqrt(sum / (double)samples);
}

static void test_tables_and_dsp(void)
{
    static const int raw[] = {0, 32, 64, 96, 127};
    static const float depth[] = {
        0.0018989747f, 0.2177159342f, 0.4423654609f,
        0.6752545276f, 0.9088115250f
    };
    static const float shuffle[] = {
        0.9107509498f, 0.8279992878f, 0.6842654910f,
        0.4228330502f, 0.0075996247f
    };
    static const float speed[] = {
        0.2702702703f, 7.2972972973f, 19.7297297297f,
        41.6216216216f, 80.0f
    };
    slicer_state_t state;
    int value;

    assert(slicer_pattern_for_raw(-1) == 1);
    assert(slicer_pattern_for_raw(0) == 1);
    assert(slicer_pattern_for_raw(3) == 1);
    assert(slicer_pattern_for_raw(4) == 2);
    assert(slicer_pattern_for_raw(123) == 31);
    assert(slicer_pattern_for_raw(124) == 32);
    assert(slicer_pattern_for_raw(127) == 32);
    assert(slicer_pattern_for_raw(200) == 32);
    for (int r = 0; r < 128; ++r) {
        assert(slicer_pattern_for_raw(r) == r / 4 + 1);
        assert(slicer_pattern_index_for_raw(r) == r / 4);
    }
    for (int index = 0; index < SLICER_PATTERN_COUNT; ++index) {
        assert(slicer_pattern_raw_for_index(index) == index * 4);
        for (int offset = 0; offset < 4; ++offset)
            assert(slicer_pattern_index_for_raw(index * 4 + offset) == index);
    }
    assert(slicer_pattern_raw_for_index(-1) == 0);
    assert(slicer_pattern_raw_for_index(32) == 124);

    for (size_t i = 0; i < sizeof(raw) / sizeof(raw[0]); ++i) {
        close_enough(slicer_depth_for_raw(raw[i]), depth[i], 2.0e-7f);
        close_enough(slicer_shuffle_depth_for_raw(raw[i]), shuffle[i], 2.0e-7f);
        close_enough(slicer_speed_hz_for_raw(raw[i], 0), speed[i], 2.0e-5f);
    }
    for (int r = 1; r < 128; ++r) {
        assert(slicer_depth_for_raw(r) > slicer_depth_for_raw(r - 1));
        assert(slicer_shuffle_depth_for_raw(r) >= 0.0f &&
               slicer_shuffle_depth_for_raw(r) <= 1.0f);
        assert(slicer_speed_hz_for_raw(r, 0) >=
               slicer_speed_hz_for_raw(r - 1, 0));
    }
    assert(slicer_shuffle_depth_for_raw(127) <
           slicer_shuffle_depth_for_raw(0));

    /* Complete synchronized plateau boundaries, including the independently
     * published raw-127 endpoint. */
    close_enough(slicer_speed_hz_for_raw(0, 1), 1.6216216216f, 2.0e-6f);
    close_enough(slicer_speed_hz_for_raw(6, 1), 1.6216216216f, 2.0e-6f);
    close_enough(slicer_speed_hz_for_raw(7, 1), 1.8918918919f, 2.0e-6f);
    close_enough(slicer_speed_hz_for_raw(126, 1), 191.8918918919f, 3.0e-5f);
    close_enough(slicer_speed_hz_for_raw(127, 1), 151.8918918919f, 3.0e-5f);

    /* All published envelopes are bounded and retain an observable shape. */
    for (int pattern = 1; pattern <= 32; ++pattern) {
        float minimum = 1.0f;
        float maximum = 0.0f;
        for (int bin = 0; bin < 128; ++bin) {
            float envelope = slicer_envelope_value(pattern, bin);
            assert(envelope >= 0.0f && envelope <= 1.0f);
            if (envelope < minimum) minimum = envelope;
            if (envelope > maximum) maximum = envelope;
        }
        assert(maximum - minimum > 0.1f);
    }
    close_enough(slicer_envelope_value(1, 0), 0.3765f, 1.0e-7f);
    close_enough(slicer_envelope_value(1, 20), 1.0f, 1.0e-7f);
    close_enough(slicer_envelope_value(32, 127), 0.7152f, 1.0e-7f);

    assert(slicer_init(&state, 48000) == 0);
    assert(state.params.pattern == 0 && state.params.speed == 64);
    assert(state.params.depth == 127 && state.params.shuffle == 0);
    assert(state.params.mode == 0 && state.params.sync == 0);
    {
        int16_t silence[512] = {0};
        int remaining = 58608; /* 1221.0 ms at the approved 48 kHz rate. */
        while (remaining > 0) {
            int block = remaining > 256 ? 256 : remaining;
            slicer_process(&state, silence, block);
            remaining -= block;
        }
        assert(state.phase < 1.0e-6 || state.phase > 1.0 - 1.0e-6);
    }
    assert(slicer_init(&state, 44100) == 0);
    assert(slicer_init(&state, 32000) == -1);
    assert(slicer_init(NULL, 48000) == -1);
    assert(slicer_init(&state, 48000) == 0);

    static const char *keys[] = {
        "slicer_pattern", "slicer_speed", "slicer_depth", "slicer_shuffle",
        "slicer_mode", "slicer_sync"
    };
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i) {
        set_direct(&state, keys[i], -1);
        assert(slicer_get_raw(&state, keys[i], &value) == 0 && value == 0);
        set_direct(&state, keys[i], 63);
        assert(slicer_get_raw(&state, keys[i], &value) == 0 && value == 63);
        set_direct(&state, keys[i], 64);
        assert(slicer_get_raw(&state, keys[i], &value) == 0 && value == 64);
        set_direct(&state, keys[i], 200);
        assert(slicer_get_raw(&state, keys[i], &value) == 0 && value == 127);
        assert(slicer_set_param(&state, keys[i], "bad") == -1);
        assert(slicer_get_raw(&state, keys[i], &value) == 0 && value == 127);
    }

    /* DEPTH and SHUFFLE have the measured attenuation direction in audio. */
    enum { FRAMES = 48000 };
    int16_t *dry = (int16_t *)malloc(FRAMES * 2 * sizeof(*dry));
    int16_t *deep = (int16_t *)malloc(FRAMES * 2 * sizeof(*deep));
    int16_t *shuffled = (int16_t *)malloc(FRAMES * 2 * sizeof(*shuffled));
    assert(dry && deep && shuffled);
    for (int i = 0; i < FRAMES * 2; ++i) dry[i] = 12000;
    memcpy(deep, dry, FRAMES * 2 * sizeof(*deep));
    memcpy(shuffled, dry, FRAMES * 2 * sizeof(*shuffled));

    assert(slicer_init(&state, 48000) == 0);
    set_direct(&state, "slicer_depth", 0);
    slicer_process(&state, dry, FRAMES);
    assert(slicer_init(&state, 48000) == 0);
    set_direct(&state, "slicer_depth", 127);
    slicer_process(&state, deep, FRAMES);
    assert(slicer_init(&state, 48000) == 0);
    set_direct(&state, "slicer_depth", 127);
    set_direct(&state, "slicer_shuffle", 127);
    slicer_process(&state, shuffled, FRAMES);
    assert(rms(dry, FRAMES * 2) > rms(deep, FRAMES * 2));
    assert(rms(shuffled, FRAMES * 2) > rms(deep, FRAMES * 2));
    free(dry);
    free(deep);
    free(shuffled);
    slicer_destroy(&state);
}

static void expect(audio_fx_api_v2_t *api, void *instance,
                   const char *key, const char *expected)
{
    char value[2048];
    int length = api->get_param(instance, key, value, sizeof(value));
    assert(length == (int)strlen(expected));
    assert(strcmp(value, expected) == 0);
}

static void test_abi(const char *shared_object)
{
    void *handle = dlopen(shared_object, RTLD_NOW | RTLD_LOCAL);
    audio_fx_api_v2_t *(*init)(const host_api_v1_t *);
    host_api_v1_t host = {.sample_rate = 48000};
    audio_fx_api_v2_t *api;
    void *instance;
    char value[2048];
    assert(handle);
    *(void **)(&init) = dlsym(handle, "move_audio_fx_init_v2");
    assert(init);
    api = init(&host);
    assert(api);
    instance = api->create_instance(NULL,
        "{\"effect\":\"slicer\",\"slicer_pattern\":124,"
        "\"slicer_speed\":96,\"slicer_depth\":64,"
        "\"slicer_shuffle\":32,\"slicer_mode\":63,\"slicer_sync\":64}");
    assert(instance);
    expect(api, instance, "effect", "slicer");
    expect(api, instance, "effect_name", "Slicer");
    expect(api, instance, "effect_index", "3");
    expect(api, instance, "effect_count", "4");
    expect(api, instance, "slicer_pattern", "31");
    expect(api, instance, "slicer_speed", "96");
    expect(api, instance, "slicer_depth", "64");
    expect(api, instance, "slicer_shuffle", "32");
    expect(api, instance, "slicer_mode", "0");
    expect(api, instance, "slicer_sync", "1");

    assert(api->get_param(instance, "chain_params", value, sizeof(value)) > 0);
    assert(strstr(value, "\"key\":\"slicer_pattern\",\"name\":\"PATTERN\","
                         "\"type\":\"enum\"") &&
           strstr(value, "\"options\":[\"1\",\"2\",\"3\",\"4\",\"5\","
                         "\"6\",\"7\",\"8\",\"9\",\"10\",\"11\",\"12\","
                         "\"13\",\"14\",\"15\",\"16\",\"17\",\"18\","
                         "\"19\",\"20\",\"21\",\"22\",\"23\",\"24\","
                         "\"25\",\"26\",\"27\",\"28\",\"29\",\"30\","
                         "\"31\",\"32\"]") &&
           strstr(value, "LEGATO") &&
           strstr(value, "SLASH") && strstr(value, "SYNC"));
    assert(api->get_param(instance, "ui_hierarchy", value, sizeof(value)) > 0);
    assert(strstr(value, "Slicer") && strstr(value, "slicer_shuffle"));
    assert(api->get_param(instance, "state", value, sizeof(value)) > 0);
    assert(strcmp(value,
        "{\"effect\":\"slicer\",\"slicer_pattern\":\"32\","
        "\"slicer_speed\":96,\"slicer_depth\":64,"
        "\"slicer_shuffle\":32,\"slicer_mode\":63,\"slicer_sync\":64}") == 0);

    /* Every legacy numeric saved raw value migrates through its exact
     * four-value plateau and is reserialized as an unambiguous label. */
    for (int raw = 0; raw < 128; ++raw) {
        char state[128];
        char expected_index[8];
        char expected_label[40];
        (void)snprintf(state, sizeof(state),
                       "{\"effect\":\"slicer\",\"slicer_pattern\":%d}", raw);
        api->set_param(instance, "state", state);
        (void)snprintf(expected_index, sizeof(expected_index), "%d", raw / 4);
        expect(api, instance, "slicer_pattern", expected_index);
        assert(api->get_param(instance, "state", value, sizeof(value)) > 0);
        (void)snprintf(expected_label, sizeof(expected_label),
                       "\"slicer_pattern\":\"%d\"", raw / 4 + 1);
        assert(strstr(value, expected_label));
    }

    /* Host enum indices select canonical plateau starts; their quoted state
     * labels round-trip without colliding with legacy numeric raw states. */
    for (int index = 0; index < SLICER_PATTERN_COUNT; ++index) {
        char index_text[8];
        char state[128];
        char expected_label[40];
        (void)snprintf(index_text, sizeof(index_text), "%d", index);
        api->set_param(instance, "slicer_pattern", index_text);
        expect(api, instance, "slicer_pattern", index_text);
        assert(api->get_param(instance, "state", value, sizeof(value)) > 0);
        (void)snprintf(expected_label, sizeof(expected_label),
                       "\"slicer_pattern\":\"%d\"", index + 1);
        assert(strstr(value, expected_label));
        (void)snprintf(state, sizeof(state),
                       "{\"effect\":\"slicer\",\"slicer_pattern\":\"%d\"}",
                       index + 1);
        api->set_param(instance, "state", state);
        expect(api, instance, "slicer_pattern", index_text);
    }

    /* Pre-enum live ABI values above the enum range remain accepted as raw. */
    api->set_param(instance, "slicer_pattern", "124");
    expect(api, instance, "slicer_pattern", "31");

    api->set_param(instance, "slicer_mode", "64");
    expect(api, instance, "slicer_mode", "1");
    api->set_param(instance, "slicer_mode", "63");
    expect(api, instance, "slicer_mode", "0");
    api->set_param(instance, "slicer_sync", "64");
    expect(api, instance, "slicer_sync", "1");
    api->set_param(instance, "slicer_sync", "63");
    expect(api, instance, "slicer_sync", "0");
    api->set_param(instance, "slicer_mode", "1");
    expect(api, instance, "slicer_mode", "1");
    api->set_param(instance, "slicer_sync", "ON");
    expect(api, instance, "slicer_sync", "1");

    api->destroy_instance(instance);
    dlclose(handle);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    test_tables_and_dsp();
    test_abi(argv[1]);
    puts("Slicer approved-vector, controls, DSP, state, and ABI tests passed");
    return 0;
}
