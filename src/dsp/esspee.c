/* Esspee — clean-room Schwung Audio FX API v2 multi-effect container. */

#include <stddef.h>
#include <stdint.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host/audio_fx_api_v2.h"
#include "esspee_dsp.h"
#include "ko_da_ma.h"
#include "scatter.h"
#include "ha_dou.h"
#include "slicer.h"

typedef enum {
    ESSPEE_EFFECT_KO_DA_MA = 0,
    ESSPEE_EFFECT_SCATTER,
    ESSPEE_EFFECT_HA_DOU,
    ESSPEE_EFFECT_SLICER,
    ESSPEE_EFFECT_COUNT
} esspee_effect_id_t;

typedef struct {
    const char *id;
    const char *name;
    int available;
} esspee_effect_descriptor_t;

typedef struct {
    esspee_effect_id_t selected_effect;
    int sample_rate;
    kdm_state_t ko_da_ma;
    scatter_state_t scatter;
    hadou_state_t ha_dou;
    slicer_state_t slicer;
} esspee_instance_t;

static int g_host_sample_rate = 0;

static const esspee_effect_descriptor_t EFFECTS[ESSPEE_EFFECT_COUNT] = {
    {"ko-da-ma", "Ko-Da-Ma", 1},
    {"scatter", "Scatter", 1},
    {"ha-dou", "Ha-Dou", 1},
    {"slicer", "Slicer", 1}
};

static int write_value(char *buf, int buf_len, const char *value)
{
    size_t length;
    if (!buf || buf_len <= 0 || !value) return -1;
    length = strlen(value);
    if (length >= (size_t)buf_len) return -1;
    memcpy(buf, value, length + 1);
    return (int)length;
}

static int effect_from_value(const char *value, esspee_effect_id_t *effect)
{
    if (!value || !effect) return -1;
    if (strcmp(value, "0") == 0 || strcmp(value, "ko-da-ma") == 0 ||
        strcmp(value, "Ko-Da-Ma") == 0) {
        *effect = ESSPEE_EFFECT_KO_DA_MA;
        return 0;
    }
    if (strcmp(value, "1") == 0 || strcmp(value, "scatter") == 0 ||
        strcmp(value, "Scatter") == 0) {
        *effect = ESSPEE_EFFECT_SCATTER;
        return 0;
    }
    if (strcmp(value, "2") == 0 || strcmp(value, "ha-dou") == 0 ||
        strcmp(value, "Ha-Dou") == 0) {
        *effect = ESSPEE_EFFECT_HA_DOU;
        return 0;
    }
    if (strcmp(value, "3") == 0 || strcmp(value, "slicer") == 0 ||
        strcmp(value, "Slicer") == 0) {
        *effect = ESSPEE_EFFECT_SLICER;
        return 0;
    }
    return -1;
}

static int write_kdm_chain_params(char *buf, int buf_len)
{
    return write_value(buf, buf_len,
        "[{\"key\":\"time\",\"name\":\"TIME\",\"type\":\"enum\","
        "\"default\":0,\"options\":[\"1/32\",\"1/16T\",\"1/32D\","
        "\"1/16\",\"1/8T\",\"1/16D\",\"1/8\",\"1/4T\",\"1/8D\","
        "\"1/4\",\"1/2T\",\"1/4D\",\"1/2\",\"1/1T\",\"1/2D\",\"1/1\"]},"
        "{\"key\":\"feedback\",\"name\":\"FEEDBACK\",\"type\":\"int\","
        "\"min\":0,\"max\":127,\"default\":0,\"step\":1},"
        "{\"key\":\"send\",\"name\":\"SEND\",\"type\":\"int\","
        "\"min\":0,\"max\":127,\"default\":127,\"step\":1},"
        "{\"key\":\"l_damp\",\"name\":\"L DAMP\",\"type\":\"int\","
        "\"min\":0,\"max\":127,\"default\":0,\"step\":1},"
        "{\"key\":\"h_damp\",\"name\":\"H DAMP\",\"type\":\"int\","
        "\"min\":0,\"max\":127,\"default\":127,\"step\":1},"
        "{\"key\":\"mode\",\"name\":\"MODE\",\"type\":\"enum\","
        "\"default\":0,\"options\":[\"SINGLE\",\"PAN\"]}]");
}

static int write_scatter_chain_params(char *buf, int buf_len)
{
    return write_value(buf, buf_len,
        "[{\"key\":\"scatter_type\",\"name\":\"TYPE\",\"type\":\"enum\","
        "\"default\":0,\"options\":[\"1\",\"2\",\"3\",\"4\",\"5\","
        "\"6\",\"7\",\"8\",\"9\",\"10\"]},"
        "{\"key\":\"scatter_depth\",\"name\":\"DEPTH\",\"type\":\"enum\","
        "\"default\":0,\"options\":[\"10\",\"20\",\"30\",\"40\",\"50\","
        "\"60\",\"70\",\"80\",\"90\",\"100\"]},"
        "{\"key\":\"scatter_enabled\",\"name\":\"SCATTER\",\"type\":\"enum\","
        "\"default\":0,\"options\":[\"OFF\",\"ON\"]},"
        "{\"key\":\"scatter_speed\",\"name\":\"SPEED\",\"type\":\"enum\","
        "\"default\":0,\"options\":[\"SINGLE\",\"DOUBLE\"]}]");
}

static int write_hadou_chain_params(char *buf, int buf_len)
{
    return write_value(buf, buf_len,
        "[{\"key\":\"hadou_mod_depth\",\"name\":\"MOD DEPTH\",\"type\":\"int\","
        "\"min\":0,\"max\":127,\"default\":64,\"step\":1},"
        "{\"key\":\"hadou_time\",\"name\":\"TIME\",\"type\":\"int\","
        "\"min\":0,\"max\":127,\"default\":50,\"step\":1},"
        "{\"key\":\"hadou_level\",\"name\":\"LEVEL\",\"type\":\"int\","
        "\"min\":0,\"max\":127,\"default\":127,\"step\":1},"
        "{\"key\":\"hadou_low_cut\",\"name\":\"LOW CUT\",\"type\":\"enum\","
        "\"default\":0,\"options\":[\"FLAT\",\"20\",\"25\",\"31\",\"40\",\"50\","
        "\"63\",\"80\",\"100\",\"125\",\"160\",\"200\",\"250\",\"315\",\"400\","
        "\"500\",\"630\",\"800\"]},"
        "{\"key\":\"hadou_high_cut\",\"name\":\"HIGH CUT\",\"type\":\"enum\","
        "\"default\":14,\"options\":[\"630\",\"800\",\"1000\",\"1250\",\"1600\","
        "\"2000\",\"2500\",\"3150\",\"4000\",\"5000\",\"6300\",\"8000\","
        "\"10000\",\"12500\",\"FLAT\"]},"
        "{\"key\":\"hadou_pre_delay\",\"name\":\"PRE DELAY\",\"type\":\"int\","
        "\"min\":0,\"max\":127,\"default\":0,\"step\":1}]");
}

static int write_slicer_chain_params(char *buf, int buf_len)
{
    return write_value(buf, buf_len,
        "[{\"key\":\"slicer_pattern\",\"name\":\"PATTERN\",\"type\":\"enum\","
        "\"default\":0,\"options\":[\"1\",\"2\",\"3\",\"4\",\"5\",\"6\","
        "\"7\",\"8\",\"9\",\"10\",\"11\",\"12\",\"13\",\"14\",\"15\",\"16\","
        "\"17\",\"18\",\"19\",\"20\",\"21\",\"22\",\"23\",\"24\",\"25\","
        "\"26\",\"27\",\"28\",\"29\",\"30\",\"31\",\"32\"]},"
        "{\"key\":\"slicer_speed\",\"name\":\"SPEED\",\"type\":\"int\","
        "\"min\":0,\"max\":127,\"default\":64,\"step\":1},"
        "{\"key\":\"slicer_depth\",\"name\":\"DEPTH\",\"type\":\"int\","
        "\"min\":0,\"max\":127,\"default\":127,\"step\":1},"
        "{\"key\":\"slicer_shuffle\",\"name\":\"SHUFFLE\",\"type\":\"int\","
        "\"min\":0,\"max\":127,\"default\":0,\"step\":1},"
        "{\"key\":\"slicer_mode\",\"name\":\"MODE\",\"type\":\"enum\","
        "\"default\":0,\"options\":[\"LEGATO\",\"SLASH\"]},"
        "{\"key\":\"slicer_sync\",\"name\":\"SYNC\",\"type\":\"enum\","
        "\"default\":0,\"options\":[\"OFF\",\"ON\"]}]"
    );
}

static int kdm_mode_from_value(const char *value, char *raw, size_t raw_size)
{
    if (!value || !raw || raw_size < 3) return -1;
    if (strcmp(value, "PAN") == 0 || strcmp(value, "pan") == 0 ||
        strcmp(value, "1") == 0 || strcmp(value, "64") == 0) {
        (void)snprintf(raw, raw_size, "64");
        return 0;
    }
    if (strcmp(value, "SINGLE") == 0 || strcmp(value, "single") == 0 ||
        strcmp(value, "0") == 0) {
        (void)snprintf(raw, raw_size, "0");
        return 0;
    }
    return -1;
}

static int slicer_binary_from_value(const char *value, char *raw,
                                    size_t raw_size)
{
    if (!value || !raw || raw_size < 3) return -1;
    if (strcmp(value, "1") == 0 || strcmp(value, "ON") == 0 ||
        strcmp(value, "on") == 0 || strcmp(value, "SLASH") == 0 ||
        strcmp(value, "slash") == 0) {
        (void)snprintf(raw, raw_size, "64");
        return 0;
    }
    if (strcmp(value, "0") == 0 || strcmp(value, "OFF") == 0 ||
        strcmp(value, "off") == 0 || strcmp(value, "LEGATO") == 0 ||
        strcmp(value, "legato") == 0) {
        (void)snprintf(raw, raw_size, "0");
        return 0;
    }
    return -1;
}

/* The host ABI represents enum selections as zero-based indices. Values above
 * that range are retained as a compatibility path for pre-enum raw callers. */
static int slicer_pattern_from_public_value(const char *value, char *raw,
                                            size_t raw_size)
{
    char *end;
    long parsed;
    if (!value || !raw || raw_size < 12 || *value == '\0') return -1;
    parsed = strtol(value, &end, 10);
    if (end == value || *end != '\0' || parsed < 0 || parsed > 127) return -1;
    if (parsed < SLICER_PATTERN_COUNT)
        parsed = slicer_pattern_raw_for_index((int)parsed);
    (void)snprintf(raw, raw_size, "%d", (int)parsed);
    return 0;
}

static int slicer_pattern_from_label(const char *value, char *raw,
                                     size_t raw_size)
{
    char *end;
    long pattern;
    if (!value || !raw || raw_size < 12 || *value == '\0') return -1;
    pattern = strtol(value, &end, 10);
    if (end == value || *end != '\0' || pattern < 1 ||
        pattern > SLICER_PATTERN_COUNT) return -1;
    (void)snprintf(raw, raw_size, "%d",
                   slicer_pattern_raw_for_index((int)pattern - 1));
    return 0;
}

static const char *find_json_value(const char *json, const char *key,
                                   char *value, size_t value_size,
                                   int *was_string)
{
    char needle[40];
    const char *position;
    const char *end;
    size_t length;
    if (!json || !key || !value || value_size == 0) return NULL;
    if (was_string) *was_string = 0;
    if (snprintf(needle, sizeof(needle), "\"%s\"", key) < 0) return NULL;
    position = strstr(json, needle);
    if (!position) return NULL;
    position = strchr(position + strlen(needle), ':');
    if (!position) return NULL;
    ++position;
    while (*position == ' ' || *position == '\t' ||
           *position == '\r' || *position == '\n') ++position;
    if (*position == '"') {
        if (was_string) *was_string = 1;
        ++position;
        end = strchr(position, '"');
    } else {
        end = position;
        while ((*end >= '0' && *end <= '9') || *end == '-') ++end;
    }
    if (!end) return NULL;
    length = (size_t)(end - position);
    if (length == 0 || length >= value_size) return NULL;
    memcpy(value, position, length);
    value[length] = '\0';
    return value;
}

static void restore_state(esspee_instance_t *instance, const char *json)
{
    static const char *keys[] = {
        "time", "feedback", "send", "l_damp", "h_damp", "mode",
        "scatter_type", "scatter_depth", "scatter_enabled", "scatter_speed",
        "hadou_mod_depth", "hadou_time", "hadou_level", "hadou_low_cut",
        "hadou_high_cut", "hadou_pre_delay", "slicer_pattern", "slicer_speed",
        "slicer_depth", "slicer_shuffle", "slicer_mode", "slicer_sync"
    };
    char value[32];
    char *end;
    char raw[16];
    esspee_effect_id_t effect;
    int was_string;
    if (!instance || !json) return;
    if (find_json_value(json, "effect", value, sizeof(value), NULL) &&
        effect_from_value(value, &effect) == 0)
        instance->selected_effect = effect;
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i) {
        if (find_json_value(json, keys[i], value, sizeof(value), &was_string)) {
            if (strcmp(keys[i], "time") == 0 && value[0] >= '0' &&
                value[0] <= '9') {
                int index = kdm_time_index_from_value(value, 1);
                if (index >= 0) instance->ko_da_ma.params.time = index;
            } else if (strcmp(keys[i], "slicer_pattern") == 0 && was_string) {
                if (slicer_pattern_from_label(value, raw, sizeof(raw)) == 0)
                    (void)slicer_set_param(&instance->slicer, keys[i], raw);
            } else {
                if (kdm_set_param(&instance->ko_da_ma, keys[i], value) != 0) {
                    int scatter_result = -1;
                    long parsed = strtol(value, &end, 10);
                    if (end != value && *end == '\0' &&
                        parsed >= 0 && parsed <= INT_MAX)
                        scatter_result = scatter_set_param_index(
                            &instance->scatter, keys[i], (int)parsed);
                    if (scatter_result != 0 &&
                        hadou_set_param(&instance->ha_dou,
                                        keys[i], value) != 0)
                        (void)slicer_set_param(&instance->slicer,
                                               keys[i], value);
                }
            }
        }
    }
    (void)kdm_set_param(&instance->ko_da_ma, "time",
                        kdm_time_label_for_raw(instance->ko_da_ma.params.time));
}

static void *create_instance(const char *module_dir, const char *config_json)
{
    esspee_instance_t *instance;
    (void)module_dir;
    instance = (esspee_instance_t *)calloc(1, sizeof(*instance));
    if (!instance) return NULL;
    instance->selected_effect = ESSPEE_EFFECT_KO_DA_MA;
    instance->sample_rate = g_host_sample_rate;
    if (kdm_init(&instance->ko_da_ma, instance->sample_rate) != 0) {
        free(instance);
        return NULL;
    }
    if (scatter_init(&instance->scatter, instance->sample_rate) != 0) {
        kdm_destroy(&instance->ko_da_ma);
        free(instance);
        return NULL;
    }
    if (hadou_init(&instance->ha_dou, instance->sample_rate) != 0) {
        kdm_destroy(&instance->ko_da_ma);
        scatter_destroy(&instance->scatter);
        free(instance);
        return NULL;
    }
    if (slicer_init(&instance->slicer, instance->sample_rate) != 0) {
        kdm_destroy(&instance->ko_da_ma);
        scatter_destroy(&instance->scatter);
        hadou_destroy(&instance->ha_dou);
        free(instance);
        return NULL;
    }
    restore_state(instance, config_json);
    return instance;
}

static void destroy_instance(void *opaque)
{
    esspee_instance_t *instance = (esspee_instance_t *)opaque;
    if (!instance) return;
    kdm_destroy(&instance->ko_da_ma);
    scatter_destroy(&instance->scatter);
    hadou_destroy(&instance->ha_dou);
    slicer_destroy(&instance->slicer);
    free(instance);
}

static void process_block(void *opaque, int16_t *audio, int frames)
{
    /* The public ABI provides no concurrent-callback contract. Per-instance
     * process/set/destroy calls must be serialized by the host. */
    esspee_instance_t *instance = (esspee_instance_t *)opaque;
    if (!instance || !audio || frames <= 0) return;
    if (instance->selected_effect == ESSPEE_EFFECT_KO_DA_MA)
        kdm_process(&instance->ko_da_ma, audio, frames);
    else if (instance->selected_effect == ESSPEE_EFFECT_SCATTER)
        scatter_process(&instance->scatter, audio, frames);
    else if (instance->selected_effect == ESSPEE_EFFECT_HA_DOU)
        hadou_process(&instance->ha_dou, audio, frames);
    else if (instance->selected_effect == ESSPEE_EFFECT_SLICER)
        slicer_process(&instance->slicer, audio, frames);
}

static void set_param(void *opaque, const char *key, const char *value)
{
    esspee_instance_t *instance = (esspee_instance_t *)opaque;
    esspee_effect_id_t effect;
    char raw[16];
    if (!instance || !key || !value) return;
    if (strcmp(key, "effect") == 0 || strcmp(key, "effect_index") == 0) {
        if (effect_from_value(value, &effect) == 0)
            instance->selected_effect = effect;
    } else if (strcmp(key, "state") == 0) {
        restore_state(instance, value);
    } else if (strcmp(key, "mode") == 0 &&
               kdm_mode_from_value(value, raw, sizeof(raw)) == 0) {
        (void)kdm_set_param(&instance->ko_da_ma, key, raw);
    } else if ((strcmp(key, "slicer_mode") == 0 ||
                strcmp(key, "slicer_sync") == 0) &&
               slicer_binary_from_value(value, raw, sizeof(raw)) == 0) {
        (void)slicer_set_param(&instance->slicer, key, raw);
    } else if (strcmp(key, "slicer_pattern") == 0 &&
               slicer_pattern_from_public_value(value, raw, sizeof(raw)) == 0) {
        (void)slicer_set_param(&instance->slicer, key, raw);
    } else {
        if (kdm_set_param(&instance->ko_da_ma, key, value) != 0 &&
            scatter_set_param(&instance->scatter, key, value) != 0 &&
            hadou_set_param(&instance->ha_dou, key, value) != 0)
            (void)slicer_set_param(&instance->slicer, key, value);
    }
}

static int get_param(void *opaque, const char *key, char *buf, int buf_len)
{
    esspee_instance_t *instance = (esspee_instance_t *)opaque;
    const esspee_effect_descriptor_t *effect;
    char value[256];
    int raw;
    if (!instance || !key) return -1;
    if ((unsigned)instance->selected_effect >= ESSPEE_EFFECT_COUNT) return -1;
    effect = &EFFECTS[instance->selected_effect];

    if (strcmp(key, "name") == 0) return write_value(buf, buf_len, "Esspee");
    if (strcmp(key, "effect") == 0) return write_value(buf, buf_len, effect->id);
    if (strcmp(key, "effect_index") == 0) {
        (void)snprintf(value, sizeof(value), "%d", (int)instance->selected_effect);
        return write_value(buf, buf_len, value);
    }
    if (strcmp(key, "effect_name") == 0) return write_value(buf, buf_len, effect->name);
    if (strcmp(key, "effect_available") == 0)
        return write_value(buf, buf_len, effect->available ? "1" : "0");
    if (strcmp(key, "effect_count") == 0) return write_value(buf, buf_len, "4");
    if (strcmp(key, "sample_rate") == 0) {
        (void)snprintf(value, sizeof(value), "%d", instance->sample_rate);
        return write_value(buf, buf_len, value);
    }
    if (strcmp(key, "status") == 0) return write_value(buf, buf_len, "available");
    if (strcmp(key, "chain_params") == 0) {
        if (instance->selected_effect == ESSPEE_EFFECT_SCATTER)
            return write_scatter_chain_params(buf, buf_len);
        if (instance->selected_effect == ESSPEE_EFFECT_HA_DOU)
            return write_hadou_chain_params(buf, buf_len);
        if (instance->selected_effect == ESSPEE_EFFECT_SLICER)
            return write_slicer_chain_params(buf, buf_len);
        return write_kdm_chain_params(buf, buf_len);
    }
    if (strcmp(key, "time_label") == 0)
        return write_value(buf, buf_len,
                           kdm_time_label_for_raw(instance->ko_da_ma.params.time));
    if (kdm_get_raw(&instance->ko_da_ma, key, &raw) == 0) {
        if (strcmp(key, "mode") == 0)
            (void)snprintf(value, sizeof(value), "%d", raw >= 64 ? 1 : 0);
        else
            (void)snprintf(value, sizeof(value), "%d", raw);
        return write_value(buf, buf_len, value);
    }
    if (scatter_get_param(&instance->scatter, key, &raw) == 0) {
        (void)snprintf(value, sizeof(value), "%d", raw);
        return write_value(buf, buf_len, value);
    }
    if (hadou_get_raw(&instance->ha_dou, key, &raw) == 0) {
        (void)snprintf(value, sizeof(value), "%d", raw);
        return write_value(buf, buf_len, value);
    }
    if (slicer_get_raw(&instance->slicer, key, &raw) == 0) {
        if (strcmp(key, "slicer_pattern") == 0)
            raw = slicer_pattern_index_for_raw(raw);
        else if (strcmp(key, "slicer_mode") == 0 ||
            strcmp(key, "slicer_sync") == 0)
            raw = raw >= 64 ? 1 : 0;
        (void)snprintf(value, sizeof(value), "%d", raw);
        return write_value(buf, buf_len, value);
    }
    if (strcmp(key, "state") == 0) {
        if (instance->selected_effect == ESSPEE_EFFECT_SCATTER) {
            const scatter_params_t *s = &instance->scatter.params;
            (void)snprintf(value, sizeof(value),
                "{\"effect\":\"scatter\",\"scatter_type\":%d,"
                "\"scatter_depth\":%d,\"scatter_enabled\":%d,"
                "\"scatter_speed\":%d}",
                s->type, s->depth, s->enabled, s->speed);
            return write_value(buf, buf_len, value);
        }
        if (instance->selected_effect == ESSPEE_EFFECT_HA_DOU) {
            const hadou_params_t *h = &instance->ha_dou.params;
            (void)snprintf(value, sizeof(value),
                "{\"effect\":\"ha-dou\",\"hadou_mod_depth\":%d,"
                "\"hadou_time\":%d,\"hadou_level\":%d,"
                "\"hadou_low_cut\":%d,\"hadou_high_cut\":%d,"
                "\"hadou_pre_delay\":%d}",
                h->mod_depth, h->time, h->level,
                h->low_cut, h->high_cut, h->pre_delay);
            return write_value(buf, buf_len, value);
        }
        if (instance->selected_effect == ESSPEE_EFFECT_SLICER) {
            const slicer_params_t *s = &instance->slicer.params;
            (void)snprintf(value, sizeof(value),
                "{\"effect\":\"slicer\",\"slicer_pattern\":\"%d\","
                "\"slicer_speed\":%d,\"slicer_depth\":%d,"
                "\"slicer_shuffle\":%d,\"slicer_mode\":%d,"
                "\"slicer_sync\":%d}", slicer_pattern_for_raw(s->pattern),
                s->speed, s->depth,
                s->shuffle, s->mode, s->sync);
            return write_value(buf, buf_len, value);
        }
        const kdm_params_t *p = &instance->ko_da_ma.params;
        (void)snprintf(value, sizeof(value),
            "{\"effect\":\"ko-da-ma\",\"time\":\"%s\",\"feedback\":%d,"
            "\"send\":%d,\"l_damp\":%d,\"h_damp\":%d,\"mode\":%d}",
            kdm_time_label_for_raw(p->time), p->feedback, p->send,
            p->l_damp, p->h_damp, p->mode);
        return write_value(buf, buf_len, value);
    }
    if (strcmp(key, "ui_hierarchy") == 0) {
        if (instance->selected_effect == ESSPEE_EFFECT_SCATTER)
            return write_value(buf, buf_len,
                "{\"modes\":null,\"levels\":{\"root\":{\"name\":\"Scatter\","
                "\"list_param\":\"effect_index\",\"count_param\":\"effect_count\","
                "\"name_param\":\"effect_name\",\"children\":null,"
                "\"knobs\":[\"scatter_type\",\"scatter_depth\","
                "\"scatter_enabled\",\"scatter_speed\"],"
                "\"params\":[\"scatter_type\",\"scatter_depth\","
                "\"scatter_enabled\",\"scatter_speed\"]}}}");
        if (instance->selected_effect == ESSPEE_EFFECT_HA_DOU)
            return write_value(buf, buf_len,
                "{\"modes\":null,\"levels\":{\"root\":{\"name\":\"Ha-Dou\","
                "\"list_param\":\"effect_index\",\"count_param\":\"effect_count\","
                "\"name_param\":\"effect_name\",\"children\":null,"
                "\"knobs\":[\"hadou_mod_depth\",\"hadou_time\","
                "\"hadou_level\",\"hadou_low_cut\",\"hadou_high_cut\","
                "\"hadou_pre_delay\"],"
                "\"params\":[\"hadou_mod_depth\",\"hadou_time\","
                "\"hadou_level\",\"hadou_low_cut\",\"hadou_high_cut\","
                "\"hadou_pre_delay\"]}}}");
        if (instance->selected_effect == ESSPEE_EFFECT_SLICER)
            return write_value(buf, buf_len,
                "{\"modes\":null,\"levels\":{\"root\":{\"name\":\"Slicer\","
                "\"list_param\":\"effect_index\",\"count_param\":\"effect_count\","
                "\"name_param\":\"effect_name\",\"children\":null,"
                "\"knobs\":[\"slicer_pattern\",\"slicer_speed\","
                "\"slicer_depth\",\"slicer_shuffle\",\"slicer_mode\","
                "\"slicer_sync\"],\"params\":[\"slicer_pattern\","
                "\"slicer_speed\",\"slicer_depth\",\"slicer_shuffle\","
                "\"slicer_mode\",\"slicer_sync\"]}}}");
        return write_value(buf, buf_len,
            "{\"modes\":null,\"levels\":{\"root\":{\"name\":\"Ko-Da-Ma\","
            "\"list_param\":\"effect_index\",\"count_param\":\"effect_count\","
            "\"name_param\":\"effect_name\",\"children\":null,"
            "\"knobs\":[\"time\",\"feedback\",\"send\",\"l_damp\","
            "\"h_damp\",\"mode\"],"
            "\"params\":[\"time\",\"feedback\",\"send\",\"l_damp\","
            "\"h_damp\",\"mode\"]}}}");
    }
    return -1;
}

static audio_fx_api_v2_t API = {
    AUDIO_FX_API_VERSION_2,
    create_instance,
    destroy_instance,
    process_block,
    set_param,
    get_param,
    NULL
};

#if defined(__GNUC__)
__attribute__((visibility("default")))
#endif
audio_fx_api_v2_t *move_audio_fx_init_v2(const host_api_v1_t *host)
{
    if (!host || (host->sample_rate != 44100 &&
                  host->sample_rate != ESSPEE_SAMPLE_RATE)) return NULL;
    g_host_sample_rate = host->sample_rate;
    return &API;
}
