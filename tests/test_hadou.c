/*
 * Ha-Dou lifecycle, parameter routing, and state serialization tests.
 * Mirrors the structure of test_scatter.c — load the shared library,
 * create an instance, switch to Ha-Dou, exercise all 6 controls, and
 * verify the effect processes audio without crashing.
 */

#include "../src/dsp/host/plugin_api_v1.h"
#include "../src/dsp/host/audio_fx_api_v2.h"

#include <assert.h>
#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static audio_fx_api_v2_t *api;
static void *handle;

static void load_api(const char *so_path)
{
    handle = dlopen(so_path, RTLD_NOW | RTLD_LOCAL);
    assert(handle);
    audio_fx_api_v2_t *(*init)(const host_api_v1_t *);
    *(void **)(&init) = dlsym(handle, "move_audio_fx_init_v2");
    assert(init);
    host_api_v1_t host = {.sample_rate = 48000};
    api = init(&host);
    assert(api);
}

static void *create_instance(void)
{
    void *instance = api->create_instance(NULL, NULL);
    assert(instance);
    return instance;
}

static void set(void *instance, const char *key, const char *value)
{
    api->set_param(instance, key, value);
}

static int get(void *instance, const char *key, char *buf, int buf_len)
{
    return api->get_param(instance, key, buf, buf_len);
}

static void expect(void *instance, const char *key, const char *expected)
{
    char buf[512];
    int written = get(instance, key, buf, sizeof(buf));
    assert(written == (int)strlen(expected));
    if (strcmp(buf, expected) != 0) {
        fprintf(stderr, "FAIL: %s expected '%s', got '%s'\n", key, expected, buf);
        assert(0);
    }
}

/* Verify a get_param returns a value that parses to the expected int. */
static void expect_int(void *instance, const char *key, int expected)
{
    char buf[512];
    int written = get(instance, key, buf, sizeof(buf));
    assert(written > 0);
    assert(atoi(buf) == expected);
}

/* Process a block of audio and check that the effect produces non-silent
 * output when the wet path should be active. */
static void process_block(void *instance, int16_t *audio, int frames)
{
    api->process_block(instance, audio, frames);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    load_api(argv[1]);
    void *instance = create_instance();

    /* Select Ha-Dou (effect index 2). */
    set(instance, "effect", "ha-dou");
    expect(instance, "effect", "ha-dou");
    expect(instance, "effect_name", "Ha-Dou");
    expect_int(instance, "effect_index", 2);
    expect_int(instance, "effect_count", 4);

    /* chain_params should include hadou_ keys. */
    char buf[2048];
    int written = get(instance, "chain_params", buf, sizeof(buf));
    assert(written > 0);
    assert(strstr(buf, "hadou_mod_depth") != NULL);
    assert(strstr(buf, "hadou_time") != NULL);
    assert(strstr(buf, "hadou_level") != NULL);
    assert(strstr(buf, "hadou_low_cut") != NULL);
    assert(strstr(buf, "hadou_high_cut") != NULL);
    assert(strstr(buf, "hadou_pre_delay") != NULL);

    /* ui_hierarchy should mention Ha-Dou. */
    written = get(instance, "ui_hierarchy", buf, sizeof(buf));
    assert(written > 0);
    assert(strstr(buf, "Ha-Dou") != NULL);
    assert(strstr(buf, "hadou_mod_depth") != NULL);

    /* Set each parameter and verify round-trip. */
    set(instance, "hadou_mod_depth", "100");
    expect_int(instance, "hadou_mod_depth", 100);
    set(instance, "hadou_time", "75");
    expect_int(instance, "hadou_time", 75);
    set(instance, "hadou_level", "50");
    expect_int(instance, "hadou_level", 50);
    set(instance, "hadou_low_cut", "5");
    expect_int(instance, "hadou_low_cut", 5);
    set(instance, "hadou_high_cut", "10");
    expect_int(instance, "hadou_high_cut", 10);
    set(instance, "hadou_low_cut", "20");
    expect_int(instance, "hadou_low_cut", 1);
    set(instance, "hadou_low_cut", "FLAT");
    expect_int(instance, "hadou_low_cut", 0);
    set(instance, "hadou_high_cut", "630");
    expect_int(instance, "hadou_high_cut", 0);
    set(instance, "hadou_high_cut", "FLAT");
    expect_int(instance, "hadou_high_cut", 14);
    set(instance, "hadou_pre_delay", "30");
    expect_int(instance, "hadou_pre_delay", 30);

    /* Out-of-range values should clamp. */
    set(instance, "hadou_mod_depth", "200");
    expect_int(instance, "hadou_mod_depth", 127);
    set(instance, "hadou_mod_depth", "-5");
    expect_int(instance, "hadou_mod_depth", 0);

    /* State serialization should include ha-dou and all params. */
    written = get(instance, "state", buf, sizeof(buf));
    assert(written > 0);
    assert(strstr(buf, "\"effect\":\"ha-dou\"") != NULL);
    assert(strstr(buf, "\"hadou_mod_depth\":") != NULL);

    /* Process audio: 1024 frames of 100 Hz sine, expect non-zero output. */
    int frames = 1024;
    int16_t *audio = (int16_t *)calloc((size_t)frames * 2, sizeof(int16_t));
    for (int i = 0; i < frames; ++i) {
        float sample = 0.3f * sinf(2.0f * 3.14159f * 100.0f * i / 48000.0f);
        audio[i * 2] = (int16_t)(sample * 32767.0f);
        audio[i * 2 + 1] = audio[i * 2];
    }
    process_block(instance, audio, frames);

    /* With level=50, mod_depth=0, time=75, the output should not be all-zero. */
    int has_signal = 0;
    for (int i = 0; i < frames * 2; ++i) {
        if (audio[i] != 0) { has_signal = 1; break; }
    }
    assert(has_signal);

    /* Process a second block to allow the feedback/delay to ring. */
    process_block(instance, audio, frames);

    /* Verify dry signal passes through when level=0 (no wet). */
    set(instance, "hadou_level", "0");
    set(instance, "hadou_time", "0");
    for (int i = 0; i < frames * 2; ++i) audio[i] = 0;
    for (int i = 0; i < frames; ++i) {
        float sample = 0.3f * sinf(2.0f * 3.14159f * 100.0f * i / 48000.0f);
        audio[i * 2] = (int16_t)(sample * 32767.0f);
        audio[i * 2 + 1] = audio[i * 2];
    }
    process_block(instance, audio, frames);
    /* Dry should pass through — output should be non-zero. */
    has_signal = 0;
    for (int i = 0; i < frames * 2; ++i) {
        if (audio[i] != 0) { has_signal = 1; break; }
    }
    assert(has_signal);

    free(audio);
    api->destroy_instance(instance);
    dlclose(handle);
    printf("Ha-Dou lifecycle, controls, state, and processing tests passed\n");
    return 0;
}
