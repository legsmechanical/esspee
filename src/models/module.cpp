// Schwung Audio FX v2 adapter for the standalone dm-404 effect models.
#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

#include "audio_fx_api_v2.h"
#include "fx.h"

namespace {

constexpr int kControls = 8;
constexpr int kFadeFrames = 128;
// Saved state names its control layout; state without one predates these
// controls and keeps only its effect.
constexpr int kLayout = 4;
constexpr const char *kControlKeys[kControls] = {
    "control_1", "control_2", "control_3", "control_4",
    "control_5", "control_6", "control_7", "control_8"
};

#include "labels.inc"

enum Kind { kLinear, kList, kSync, kFree };

struct Control {
    const char *name;
    Kind kind;
    int offset;  // the parameter written (kSync: the effect's SYNC switch)
    int aux;     // kSync: the TIME/RATE parameter; kFree: the SYNC control's position
    int lo, hi;  // shown range (lists: 0 .. options - 1)
    int rlo, rhi; // raw range it covers
    const char *const *labels;
    int initial; // shown value
    const char *unit = nullptr; // shown after a number
};

template <size_t n>
constexpr Control List(const char *name, int offset, const char *const (&labels)[n], int initial)
{
    return {name, kList, offset, 0, 0, int(n) - 1, 0, int(n) - 1, labels, initial};
}
template <size_t n>
constexpr Control Spread(const char *name, int offset, const char *const (&labels)[n], int initial)
{
    return {name, kList, offset, 0, 0, int(n) - 1, 0, 255, labels, initial};
}
template <size_t n>
constexpr Control Sync(const char *name, int offset, int time, const char *const (&labels)[n], int initial)
{
    return {name, kSync, offset, time, 0, int(n) - 1, 0, 255, labels, initial};
}
// A free TIME that reads in its own unit: a list spread over the raw range.
template <size_t n>
constexpr Control FreeList(const char *name, int offset, int link, const char *const (&labels)[n], int initial)
{
    return {name, kFree, offset, link, 0, int(n) - 1, 0, 255, labels, initial};
}
#define PCT(name, offset, initial) Control{name, kLinear, offset, 0, 0, 100, 0, 255, nullptr, initial}
#define BIP(name, offset, initial) Control{name, kLinear, offset, 0, -100, 100, 0, 255, nullptr, initial}
#define FBK(name, offset, initial) Control{name, kLinear, offset, 0, 0, 99, 0, 255, nullptr, initial, "%"}
#define INTU(name, offset, lo, hi, rlo, rhi, unit, initial) \
    Control{name, kLinear, offset, 0, lo, hi, rlo, rhi, nullptr, initial, unit}
#define FREEL(name, offset, link, labels, initial) FreeList(name, offset, link, labels, initial)
#define INT(name, offset, lo, hi, rlo, rhi, initial) \
    Control{name, kLinear, offset, 0, lo, hi, rlo, rhi, nullptr, initial}
#define FREE(name, offset, link, initial) Control{name, kFree, offset, link, 0, 100, 0, 255, nullptr, initial}
#define LIST(name, offset, labels, initial) List(name, offset, labels, initial)
#define SPREAD(name, offset, labels, initial) Spread(name, offset, labels, initial)
#define SYNC(name, offset, time, labels, initial) Sync(name, offset, time, labels, initial)

struct Model {
    int id;
    const char *name;
    int count;
    Control controls[kControls];
    // Raw values of the parameters no control writes; -1 leaves one unset.
    int defaults[sp404fx::Effect::kMaxParams];
};

constexpr Model kModels[] = {
#include "catalog.inc"
};

// A shown value on [lo, hi] as a raw value on [rlo, rhi].
constexpr int Scale(int value, int lo, int hi, int rlo, int rhi)
{
    return hi == lo ? rlo : rlo + ((value - lo) * (rhi - rlo) * 2 + (hi - lo)) / (2 * (hi - lo));
}

constexpr bool CatalogValid()
{
    for (const auto &model : kModels) {
        if (model.count < 1 || model.count > kControls)
            return false;
        for (int i = 0; i < model.count; ++i) {
            const auto &c = model.controls[i];
            if (c.initial < c.lo || c.initial > c.hi || c.offset < 0 || c.offset >= fxp::kParamCount[model.id])
                return false;
            if (c.kind == kFree && (c.aux < 0 || c.aux >= model.count || model.controls[c.aux].kind != kSync))
                return false;
            if (c.kind == kSync && (c.aux < 0 || c.aux >= fxp::kParamCount[model.id]))
                return false;
        }
    }
    return true;
}
static_assert(CatalogValid(), "catalog.inc: a control is out of range");
constexpr int kModelCount = sizeof(kModels) / sizeof(kModels[0]);
static_assert(kModelCount == 48);

int gSampleRate = 0;
float (*gBpm)(void) = nullptr;

class Text {
public:
    Text(char *buffer, int capacity)
        : cursor_(buffer), remaining_(buffer && capacity > 0 ? capacity : 0) {}

    void append(const char *literal)
    {
        append("%s", literal);
    }

    template <typename First, typename... Args>
    void append(const char *format, First first, Args... args)
    {
        if (remaining_ == 0)
            return;
        const int length = std::snprintf(cursor_, remaining_, format, first, args...);
        if (length < 0 || length >= remaining_) {
            remaining_ = 0;
            return;
        }
        cursor_ += length;
        remaining_ -= length;
        used_ += length;
    }

    int result() const { return remaining_ ? used_ : -1; }

private:
    char *cursor_;
    int remaining_;
    int used_ = 0;
};

bool read_integer(const char *value, int lo, int hi, int &out)
{
    if (!value || !*value)
        return false;
    char *end = nullptr;
    errno = 0;
    const long number = std::strtol(value, &end, 10);
    if (errno || end == value || *end || number < lo || number > hi)
        return false;
    out = static_cast<int>(number);
    return true;
}

bool read_field(const char *json, const char *key, char (&value)[64])
{
    if (!json)
        return false;
    char needle[40];
    std::snprintf(needle, sizeof(needle), "\"%s\"", key);
    const char *at = std::strstr(json, needle);
    if (!at)
        return false;
    at += std::strlen(needle);
    at += std::strspn(at, " \t\r\n");
    if (*at++ != ':')
        return false;
    at += std::strspn(at, " \t\r\n");
    const bool quoted = *at == '"';
    if (quoted)
        ++at;
    const size_t length = std::strcspn(at, quoted ? "\"" : ",} \t\r\n");
    if (length == 0 || length >= sizeof(value) || (quoted && at[length] != '"'))
        return false;
    std::memcpy(value, at, length);
    value[length] = '\0';
    return true;
}

bool model_index(const char *value, int &out)
{
    if (read_integer(value, 0, kModelCount - 1, out))
        return true;
    for (int i = 0; value && i < kModelCount; ++i) {
        if (std::strcmp(value, kModels[i].name) == 0) {
            out = i;
            return true;
        }
    }
    return false;
}

int16_t to_pcm(float sample)
{
    if (!std::isfinite(sample))
        return 0;
    const float scaled = std::clamp(sample * 32768.f, -32768.f, 32767.f);
    return static_cast<int16_t>(std::lrint(scaled));
}

class Instance {
public:
    Instance(int sample_rate, float (*bpm)(void)) : bpm_(bpm)
    {
        context_.sr = static_cast<float>(sample_rate);
        for (int i = 0; i < kModelCount; ++i)
            for (int j = 0; j < kModels[i].count; ++j)
                values_[i][j] = kModels[i].controls[j].initial;
    }

    bool restore(const char *json)
    {
        int index = index_ < 0 ? 0 : index_;
        char value[64];
        if (read_field(json, "effect_index", value) || read_field(json, "effect", value))
            model_index(value, index);
        auto controls = values_[index];
        int layout = 0;
        if (read_field(json, "layout", value))
            read_integer(value, 0, 1000, layout);
        for (int i = 0; layout == kLayout && i < kModels[index].count; ++i) {
            const auto &c = kModels[index].controls[i];
            if (read_field(json, kControlKeys[i], value))
                read_integer(value, c.lo, c.hi, controls[i]);
        }
        if (!select(index))
            return false;
        for (int i = 0; i < model().count; ++i)
            set_control(i, controls[i]);
        return true;
    }

    void set(const char *key, const char *value)
    {
        if (std::strcmp(key, "effect") == 0 || std::strcmp(key, "effect_index") == 0) {
            int index;
            if (model_index(value, index))
                select(index);
            return;
        }
        if (std::strcmp(key, "state") == 0) {
            restore(value);
            return;
        }
        const int control = control_index(key);
        if (control < 0)
            return;
        const auto &parameter = model().controls[control];
        int shown;
        if (read_integer(value, parameter.lo, parameter.hi, shown))
            set_control(control, shown);
        else if (parameter.labels) {
            for (int i = parameter.lo; i <= parameter.hi; ++i)
                if (std::strcmp(value, parameter.labels[i]) == 0)
                    set_control(control, i);
        }
    }

    int get(const char *key, char *buffer, int length) const
    {
        Text result(buffer, length);
        if (std::strcmp(key, "name") == 0)
            result.append("%s", "Esspee");
        else if (std::strcmp(key, "effect") == 0 || std::strcmp(key, "effect_index") == 0)
            result.append("%d", index_);
        else if (std::strcmp(key, "effect_name") == 0)
            result.append("%s", model().name);
        else if (std::strcmp(key, "effect_count") == 0)
            result.append("%d", kModelCount);
        else if (std::strcmp(key, "sample_rate") == 0)
            result.append("%d", static_cast<int>(context_.sr));
        else if (std::strcmp(key, "state") == 0) {
            result.append("{\"effect_index\":%d,\"layout\":%d", index_, kLayout);
            for (int i = 0; i < model().count; ++i)
                result.append(",\"%s\":%d", kControlKeys[i], values_[index_][i]);
            result.append("}");
        } else if (std::strcmp(key, "chain_params") == 0) {
            result.append("[");
            for (int i = 0; i < model().count; ++i) {
                const auto &p = model().controls[i];
                result.append("%s{\"key\":\"%s\",\"name\":\"%s\",",
                              i ? "," : "", kControlKeys[i], p.name);
                if (p.labels) {
                    result.append("\"type\":\"enum\",\"default\":%d,\"options\":[", p.initial);
                    for (int j = p.lo; j <= p.hi; ++j)
                        result.append("%s\"%s\"", j > p.lo ? "," : "", p.labels[j]);
                    result.append("]}");
                } else
                    result.append("\"type\":\"int\",\"min\":%d,\"max\":%d,\"default\":%d,\"step\":1%s%s%s}",
                                  p.lo, p.hi, p.initial, p.unit ? ",\"unit\":\"" : "", p.unit ? p.unit : "",
                                  p.unit ? "\"" : "");
            }
            result.append("]");
        } else if (std::strcmp(key, "ui_hierarchy") == 0) {
            result.append("{\"modes\":null,\"levels\":{\"root\":{\"name\":\"%s\","
                          "\"list_param\":\"effect_index\",\"count_param\":\"effect_count\","
                          "\"name_param\":\"effect_name\",\"children\":null,\"knobs\":", model().name);
            control_list(result);
            result.append(",\"params\":");
            control_list(result);
            result.append("}}}");
        } else {
            const int control = control_index(key);
            if (control < 0)
                return -1;
            result.append("%d", values_[index_][control]);
        }
        return result.result();
    }

    void process(int16_t *audio, int frames)
    {
        if (bpm_) {
            const float bpm = bpm_();
            if (bpm >= 20.f && bpm <= 300.f && std::fabs(context_.bpm - bpm) >= 0.01f) {
                context_.bpm = bpm;
                effect_->Changed(sp404fx::Effect::kMaxParams);
            }
        }
        for (int i = 0; i < frames; ++i, audio += 2) {
            const float dry_l = audio[0] / 32768.f, dry_r = audio[1] / 32768.f;
            float left = dry_l, right = dry_r;
            effect_->Process(left, right);
            if (fade_ < kFadeFrames) {
                const float mix = static_cast<float>(++fade_) / kFadeFrames;
                left = dry_l + mix * (left - dry_l);
                right = dry_r + mix * (right - dry_r);
            }
            audio[0] = to_pcm(left);
            audio[1] = to_pcm(right);
        }
    }

private:
    bool select(int index)
    {
        if (index == index_)
            return true;
        const auto &next = kModels[index];
        auto effect = sp404fx::MakeEffect(next.id);
        if (!effect)
            return false;
        effect->Init(context_);
        // Unset parameters keep the model's own values, except EQ-style gains,
        // whose neutral raw value is not 0.
        for (int i = 0; i < fxp::kParamCount[next.id]; ++i) {
            const int value = next.defaults[i] >= 0 ? next.defaults[i] : fxp::kNeutral[next.id][i];
            if (next.defaults[i] >= 0 || value != 0)
                effect->Set(i, value);
        }
        written_.fill(-1);
        apply(*effect, next, values_[index]);
        effect->Changed(-1);
        effect->Engage();
        effect_ = std::move(effect);
        index_ = index;
        fade_ = 0;
        return true;
    }

    int control_index(const char *key) const
    {
        for (int i = 0; i < model().count; ++i) {
            if (std::strcmp(key, kControlKeys[i]) == 0)
                return i;
        }
        return -1;
    }

    // Writes the raw parameters the controls stand for, skipping any that
    // already hold that value.
    void apply(sp404fx::Effect &effect, const Model &m, const std::array<int, kControls> &values)
    {
        auto write = [&](int parameter, int raw) {
            if (written_[parameter] != raw) {
                written_[parameter] = raw;
                effect.Set(parameter, raw);
            }
        };
        for (int i = 0; i < m.count; ++i) {
            const auto &c = m.controls[i];
            const int v = values[i];
            switch (c.kind) {
            case kLinear:
            case kList:
                write(c.offset, Scale(v, c.lo, c.hi, c.rlo, c.rhi));
                break;
            case kSync:
                write(c.offset, v > 0);
                if (v > 0)
                    write(c.aux, Scale(v - 1, 0, c.hi - 1, c.rlo, c.rhi));
                break;
            case kFree:
                if (values[c.aux] == 0)
                    write(c.offset, Scale(v, c.lo, c.hi, c.rlo, c.rhi));
                break;
            }
        }
    }

    void set_control(int index, int value)
    {
        if (values_[index_][index] == value)
            return;
        values_[index_][index] = value;
        apply(*effect_, model(), values_[index_]);
    }

    void control_list(Text &result) const
    {
        result.append("[");
        for (int i = 0; i < model().count; ++i)
            result.append("%s\"%s\"", i ? "," : "", kControlKeys[i]);
        result.append("]");
    }

    const Model &model() const { return kModels[index_]; }

    float (*bpm_)(void);
    sp404fx::Context context_;
    std::unique_ptr<sp404fx::Effect> effect_;
    std::array<std::array<int, kControls>, kModelCount> values_{};
    std::array<int, sp404fx::Effect::kMaxParams> written_{};
    int index_ = -1;
    int fade_ = 0;
};

void *create_instance(const char *, const char *config)
{
    try {
        if (!gSampleRate)
            return nullptr;
        auto instance = std::make_unique<Instance>(gSampleRate, gBpm);
        return instance->restore(config) ? instance.release() : nullptr;
    } catch (const std::bad_alloc &) {
        return nullptr;
    }
}

void destroy_instance(void *opaque)
{
    delete static_cast<Instance *>(opaque);
}

void process_block(void *opaque, int16_t *audio, int frames)
{
    if (opaque && audio && frames > 0)
        static_cast<Instance *>(opaque)->process(audio, frames);
}

void set_param(void *opaque, const char *key, const char *value)
{
    if (!opaque || !key || !value)
        return;
    try {
        static_cast<Instance *>(opaque)->set(key, value);
    } catch (const std::bad_alloc &) {
        // Keep the active effect when the requested model cannot be allocated.
    }
}

int get_param(void *opaque, const char *key, char *buffer, int length)
{
    return opaque && key ? static_cast<Instance *>(opaque)->get(key, buffer, length) : -1;
}

audio_fx_api_v2_t kApi = {
    AUDIO_FX_API_VERSION_2, create_instance, destroy_instance, process_block, set_param, get_param, nullptr
};

} // namespace

extern "C" __attribute__((visibility("default")))
audio_fx_api_v2_t *move_audio_fx_init_v2(const host_api_v1_t *host)
{
    if (!host || (host->sample_rate != 44100 && host->sample_rate != 48000))
        return nullptr;
    gSampleRate = host->sample_rate;
    gBpm = host->get_bpm;
    return &kApi;
}
