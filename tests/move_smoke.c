/*
 * On-device smoke test for Esspee audio FX module.
 *
 * Cross-compile with the same ARM64 toolchain used for the module:
 *   aarch64-linux-gnu-gcc -O2 -std=c11 -Isrc/dsp \
 *     -o move_smoke tests/move_smoke.c src/dsp/esspee.c \
 *     src/dsp/ko_da_ma.c src/dsp/scatter.c src/dsp/ha_dou.c -lm
 *
 * Copy to Move and run:
 *   scp move_smoke ableton@move.local:/tmp/
 *   ssh ableton@move.local '/tmp/move_smoke'
 *
 * Tests: module loads, each effect processes audio without silence,
 * parameters route correctly, state serializes.
 */

#include "../src/dsp/host/plugin_api_v1.h"
#include "../src/dsp/host/audio_fx_api_v2.h"

#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Direct linking — no dlopen. The init function is in the same binary. */
extern audio_fx_api_v2_t *move_audio_fx_init_v2(const host_api_v1_t *host);

static int process_and_check(audio_fx_api_v2_t *api, void *inst,
                             const char *effect_name)
{
    /* Set effect */
    api->set_param(inst, "effect", effect_name);

    /* Fill with a test tone: 220 Hz sine, stereo interleaved int16 */
    int16_t audio[256 * 2];  /* 128 frames stereo */
    for (int i = 0; i < 128; i++) {
        float s = sinf(2.0f * 3.14159265f * 220.0f * i / 44100.0f);
        int16_t val = (int16_t)(s * 16000);
        audio[i * 2]     = val;
        audio[i * 2 + 1] = val;
    }

    /* Process a few blocks to let the effect settle */
    for (int block = 0; block < 10; block++) {
        api->process_block(inst, audio, 128);
    }

    /* Check output is not all zeros */
    int nonzero = 0;
    int max_abs = 0;
    for (int i = 0; i < 256; i++) {
        if (audio[i] != 0) nonzero++;
        int a = audio[i] < 0 ? -audio[i] : audio[i];
        if (a > max_abs) max_abs = a;
    }

    printf("  %-10s: %d nonzero samples, max_abs=%d\n",
           effect_name, nonzero, max_abs);

    return nonzero > 0 ? 0 : -1;
}

/* Unlike the basic smoke check above, prove that enabled Scatter changes the
 * signal. Dry passthrough alone would otherwise make a broken effect appear
 * healthy. Values are the labels sent by Move for these enum controls. */
static int scatter_changes_signal(audio_fx_api_v2_t *api, void *inst)
{
    int changed = 0;
    api->set_param(inst, "effect", "Scatter");
    api->set_param(inst, "scatter_type", "3");
    api->set_param(inst, "scatter_depth", "100");
    api->set_param(inst, "scatter_enabled", "ON");
    api->set_param(inst, "scatter_speed", "SINGLE");

    for (int block = 0; block < 10; ++block) {
        int16_t audio[256];
        for (int i = 0; i < 128; ++i) {
            float s = sinf(2.0f * 3.14159265f * 220.0f *
                            (block * 128 + i) / 44100.0f);
            int16_t value = (int16_t)(s * 16000);
            audio[i * 2] = value;
            audio[i * 2 + 1] = value;
        }
        api->process_block(inst, audio, 128);
        for (int i = 0; i < 256; ++i) {
            if (audio[i] != (int16_t)(sinf(2.0f * 3.14159265f * 220.0f *
                                        (block * 128 + i / 2) / 44100.0f) *
                                        16000)) {
                changed = 1;
                break;
            }
        }
    }
    printf("  Scatter enabled processing: %s\n",
           changed ? "signal changed" : "UNCHANGED");
    return changed ? 0 : -1;
}

int main(void)
{
    printf("Esspee on-device smoke test\n");
    printf("===========================\n");

    /* Initialize with Move's native sample rate */
    host_api_v1_t host = {0};
    host.api_version = MOVE_PLUGIN_API_VERSION;
    host.sample_rate = 44100;
    host.frames_per_block = 128;

    audio_fx_api_v2_t *api = move_audio_fx_init_v2(&host);
    assert(api);
    printf("API version: %u\n", api->api_version);
    assert(api->api_version == AUDIO_FX_API_VERSION_2);

    /* Create instance */
    void *inst = api->create_instance(NULL, NULL);
    assert(inst);
    printf("Instance created\n");

    /* Check status */
    char buf[256];
    int n = api->get_param(inst, "status", buf, sizeof(buf));
    assert(n > 0);
    printf("Status: %s\n", buf);
    assert(strcmp(buf, "available") == 0);

    /* Check effect count */
    n = api->get_param(inst, "effect_count", buf, sizeof(buf));
    assert(n > 0);
    printf("Effect count: %s\n", buf);
    assert(strcmp(buf, "3") == 0);

    /* Test each effect */
    int failures = 0;
    if (process_and_check(api, inst, "Ko-Da-Ma") != 0) failures++;
    if (process_and_check(api, inst, "Scatter") != 0) failures++;
    if (process_and_check(api, inst, "Ha-Dou") != 0) failures++;
    if (scatter_changes_signal(api, inst) != 0) failures++;

    /* Test Ha-Dou parameter routing */
    api->set_param(inst, "effect", "Ha-Dou");
    api->set_param(inst, "hadou_mod_depth", "127");
    api->set_param(inst, "hadou_time", "127");
    api->set_param(inst, "hadou_level", "127");

    n = api->get_param(inst, "hadou_mod_depth", buf, sizeof(buf));
    assert(n > 0);
    printf("  hadou_mod_depth: %s (expected 127)\n", buf);
    assert(strcmp(buf, "127") == 0);

    n = api->get_param(inst, "hadou_time", buf, sizeof(buf));
    assert(n > 0);
    printf("  hadou_time: %s (expected 127)\n", buf);
    assert(strcmp(buf, "127") == 0);

    /* Process audio with Ha-Dou at max settings */
    int16_t audio[256];
    for (int i = 0; i < 128; i++) {
        float s = sinf(2.0f * 3.14159265f * 220.0f * i / 44100.0f);
        int16_t val = (int16_t)(s * 16000);
        audio[i * 2]     = val;
        audio[i * 2 + 1] = val;
    }
    for (int block = 0; block < 20; block++) {
        api->process_block(inst, audio, 128);
    }
    int max_abs = 0;
    for (int i = 0; i < 256; i++) {
        int a = audio[i] < 0 ? -audio[i] : audio[i];
        if (a > max_abs) max_abs = a;
    }
    printf("  Ha-Dou max settings: max_abs=%d\n", max_abs);
    assert(max_abs > 0);

    /* Test state serialization */
    n = api->get_param(inst, "state", buf, sizeof(buf));
    if (n > 0) {
        printf("  state: %d bytes\n", n);
    }

    /* Cleanup */
    api->destroy_instance(inst);
    printf("\n");
    if (failures == 0) {
        printf("SMOKE TEST PASSED\n");
        return 0;
    } else {
        printf("SMOKE TEST FAILED: %d effects produced silence\n", failures);
        return 1;
    }
}
