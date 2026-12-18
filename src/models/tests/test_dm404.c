#include <assert.h>
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio_fx_api_v2.h"

enum { BLOCK = 128, MODELS = 48 };
static float tempo = 120.f;
static float get_bpm(void) { return tempo; }

static void check_value(const audio_fx_api_v2_t *api, void *instance,
                        const char *key, const char *expected)
{
    char text[512];
    const int length = api->get_param(instance, key, text, sizeof(text));
    if (length != (int)strlen(expected) || strcmp(text, expected) != 0)
        fprintf(stderr, "%s is %s, expected %s\n", key, length >= 0 ? text : "(none)", expected);
    assert(length == (int)strlen(expected));
    assert(strcmp(text, expected) == 0);
}

static void noise(int16_t *pcm, uint32_t *seed)
{
    for (unsigned i = 0; i < 2 * BLOCK; ++i) {
        *seed = *seed * UINT32_C(1664525) + UINT32_C(1013904223);
        pcm[i] = (int16_t)((*seed >> 19) - 4096);
    }
}

static void check_audio(const audio_fx_api_v2_t *api, void *instance, int index, int rate)
{
    int16_t audio[BLOCK * 2], dry[BLOCK * 2];
    uint32_t seed = 1;
    unsigned changed = 0;
    int peak = 0;
    /* Scatter leaves the first turn of its loop alone, so run past it. */
    const int seconds = index == 29 ? 4 : 2;
    for (int block = 0; block < seconds * rate / BLOCK; ++block) {
        if (block == rate / BLOCK && (index == 12 || index == 45 || index == 47))
            api->set_param(instance, "control_3", "ON");
        /* The Isolator starts flat. */
        if (block == 0 && index == 2)
            api->set_param(instance, "control_1", "0");
        /* Ko-Da-Ma is silent until SEND is raised. */
        if (block == 0 && index == 35)
            api->set_param(instance, "control_3", "100");
        noise(dry, &seed);
        memcpy(audio, dry, sizeof(audio));
        api->process_block(instance, audio, BLOCK);
        if (block >= (seconds - 1) * rate / BLOCK) {
            for (unsigned i = 0; i < BLOCK * 2; ++i) {
                changed += abs(audio[i] - dry[i]) > 2;
                if (abs(audio[i]) > peak)
                    peak = abs(audio[i]);
            }
        }
    }
    if (changed < 64)
        fprintf(stderr, "Model %d at %d Hz processed only %u changed samples\n", index, rate, changed);
    assert(changed >= 64 && peak > 32);
}

static void check_control_bounds(const audio_fx_api_v2_t *api, void *instance)
{
    char metadata[16384], key[20], original[16], lowest[16], highest[16];
    assert(api->get_param(instance, "chain_params", metadata, sizeof(metadata)) > 0);
    char *row = metadata;
    while ((row = strstr(row, "{\"key\":\""))) {
        assert(sscanf(row, "{\"key\":\"%19[^\"]", key) == 1);
        char *end = strchr(row, '}');
        assert(end);
        *end = '\0';
        const char *min = strstr(row, "\"min\":");
        const char *max = strstr(row, "\"max\":");
        snprintf(lowest, sizeof(lowest), "%d", min ? atoi(min + 6) : 0);
        snprintf(highest, sizeof(highest), "%d", max ? atoi(max + 6) : 1);
        assert(api->get_param(instance, key, original, sizeof(original)) > 0);
        for (int i = 0; i < 2; ++i) {
            const char *value = i ? highest : lowest;
            int16_t input[BLOCK * 2] = { 4096, -2048 };
            api->set_param(instance, key, value);
            check_value(api, instance, key, value);
            api->process_block(instance, input, BLOCK);
        }
        api->set_param(instance, key, original);
        row = end + 1;
    }
}

static void check_rate(audio_fx_init_v2_fn init, int rate)
{
    host_api_v1_t host = { .api_version = MOVE_PLUGIN_API_VERSION,
                          .sample_rate = rate, .frames_per_block = BLOCK, .get_bpm = get_bpm };
    const audio_fx_api_v2_t *api = init(&host);
    assert(api && api->api_version == AUDIO_FX_API_VERSION_2);
    void *instance = api->create_instance(NULL, NULL);
    void *second = api->create_instance(NULL, "{\"effect\":\"Isolator\",\"layout\":3,\"control_1\":23}");
    // State saved before the current control layout keeps its effect only.
    void *older = api->create_instance(NULL, "{\"effect\":\"Isolator\",\"control_1\":123}");
    assert(older);
    check_value(api, older, "control_1", "26");
    api->destroy_instance(older);
    assert(instance && second);
    check_value(api, second, "effect_name", "Isolator");
    check_value(api, second, "control_1", "23");
    check_value(api, instance, "name", "Esspee");
    check_value(api, instance, "effect_count", "48");
    check_value(api, instance, "effect_name", "Filter+Drive");

    char index_text[16], name[64], metadata[16384], state[256];
    char names[MODELS][64];
    for (int i = 0; i < MODELS; ++i) {
        tempo = 120.f;
        snprintf(index_text, sizeof(index_text), "%d", i);
        api->set_param(instance, "effect_index", index_text);
        check_value(api, instance, "effect_index", index_text);
        assert(api->get_param(instance, "effect_name", name, sizeof(name)) > 0);
        for (int j = 0; j < i; ++j)
            assert(strcmp(name, names[j]) != 0);
        strcpy(names[i], name);
        assert(api->get_param(instance, "chain_params", metadata, sizeof(metadata)) > 0);
        assert(strstr(metadata, "\"control_1\""));
        assert(api->get_param(instance, "ui_hierarchy", metadata, sizeof(metadata)) > 0);
        assert(strstr(metadata, name));
        assert(api->get_param(instance, "state", state, sizeof(state)) > 0);
        void *restored = api->create_instance(NULL, state);
        assert(restored);
        check_value(api, restored, "state", state);
        api->destroy_instance(restored);
        check_audio(api, instance, i, rate);
        check_control_bounds(api, instance);
    }

    api->set_param(instance, "effect", "Ko-Da-Ma");
    api->set_param(instance, "control_3", "70");
    api->set_param(instance, "control_6", "PAN");
    check_value(api, instance, "control_6", "1");
    api->set_param(instance, "control_1", "1/8");
    check_value(api, instance, "control_1", "6");
    assert(api->get_param(instance, "chain_params", metadata, sizeof(metadata)) > 0);
    assert(strstr(metadata, "\"options\":[\"SNGL\",\"PAN\"]"));
    api->set_param(instance, "effect_index", "48");
    api->set_param(instance, "control_3", "-1");
    api->set_param(instance, "control_3", "101");
    check_value(api, instance, "effect_name", "Ko-Da-Ma");
    check_value(api, instance, "control_3", "70");
    api->set_param(instance, "effect", "Sub Sonic");
    assert(api->get_param(instance, "control_2", metadata, sizeof(metadata)) == -1);
    api->set_param(instance, "effect", "Ko-Da-Ma");
    check_value(api, instance, "control_3", "70");
    check_value(api, second, "effect_name", "Isolator");
    check_value(api, second, "control_1", "23");
    assert(api->get_param(instance, "ui_hierarchy", metadata, 2) == -1);

    tempo = 94.f;
    int16_t impulse[BLOCK * 2] = { 1024, -1024 };
    api->process_block(instance, impulse, BLOCK);
    // Interleaved pitch-model instances start from the same local state.
    void *pitch_a = api->create_instance(NULL, "{\"effect\":\"Auto Pitch\"}");
    void *pitch_b = api->create_instance(NULL, "{\"effect\":\"Auto Pitch\"}");
    assert(pitch_a && pitch_b);
    uint32_t seed = 7;
    for (int i = 0; i < 300; ++i) {
        int16_t a[BLOCK * 2], b[BLOCK * 2];
        noise(a, &seed);
        memcpy(b, a, sizeof(a));
        api->process_block(pitch_a, a, BLOCK);
        api->process_block(pitch_b, b, BLOCK);
        assert(memcmp(a, b, sizeof(a)) == 0);
    }
    api->destroy_instance(pitch_a);
    api->destroy_instance(pitch_b);
    api->destroy_instance(second);
    api->destroy_instance(instance);
    printf("48 dm-404 models, parameter state, and audio tested at %d Hz\n", rate);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    void *module = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!module) {
        fprintf(stderr, "%s\n", dlerror());
        return 1;
    }
    audio_fx_init_v2_fn init = (audio_fx_init_v2_fn)dlsym(module, AUDIO_FX_INIT_V2_SYMBOL);
    assert(init);
    host_api_v1_t unsupported = { .sample_rate = 32000 };
    assert(!init(NULL) && !init(&unsupported));
    check_rate(init, 44100);
    check_rate(init, 48000);
    dlclose(module);
    return 0;
}
