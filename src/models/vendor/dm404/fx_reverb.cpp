// Reverbs: Reverb, Ha-Dou, SX Reverb (DaisySP's ReverbSc).
#include "reverbsc.h"
#include "fx_all.h"

namespace sp404fx {

using namespace daisysp;

namespace {

// A ReverbSc with pre-delay and input/output cut filters.
class Room
{
  public:
    ReverbSc rv;
    Delay    pre[2]{Delay(0.3f), Delay(0.3f)};
    Biquad2  lowcut, highcut;
    float    pre_samples = 1.f;

    void Init(float sr) { rv.Init(sr); }
    void Set(float sr, float feedback, float damp_hz, float pre_ms, float low_hz, float high_hz)
    {
        rv.SetFeedback(Clamp(feedback, 0.f, 0.985f));
        rv.SetLpFreq(damp_hz);
        pre_samples = std::fmax(1.f, pre_ms * 0.001f * sr);
        lowcut.Set(Biquad::HighPass, sr, low_hz, 0.7071f);
        highcut.Set(Biquad::LowPass, sr, high_hz, 0.7071f);
    }
    void Process(float l, float r, float &wl, float &wr)
    {
        pre[0].Write(l), pre[1].Write(r);
        float il = pre[0].Read(pre_samples), ir = pre[1].Read(pre_samples);
        lowcut.Process(il, ir);
        rv.Process(il, ir, &wl, &wr);
        highcut.Process(wl, wr);
    }
};

} // namespace

// 10 Reverb: TYPE 0-3 AMBI, ROOM, HALL1, HALL2.
class Reverb : public Effect
{
    Room rm_;

  public:
    void Init(const Context &c) override
    {
        Effect::Init(c);
        rm_.Init(c.sr);
    }
    void Changed(int) override
    {
        using namespace fxp::fx10;
        static const float base[4] = {0.45f, 0.65f, 0.8f, 0.88f};
        static const float damp[4] = {9000.f, 7000.f, 6000.f, 5000.f};
        const int          t       = p_[TYPE] & 3;
        const float        fb      = base[t] + N(TIME) * (0.98f - base[t]);
        rm_.Set(Sr(), fb, damp[t] * (0.6f + N(DENSITY, 10.f) * 0.6f), Clamp(float(p_[PRE_DELAY]), 0.f, 100.f),
                Pick(kLowCutHz, p_[LOW_CUT]), Has(HIGH_CUT) ? Pick(kHighDampHz, p_[HIGH_CUT]) : 16000.f);
    }
    void Process(float &l, float &r) override
    {
        float wl, wr;
        rm_.Process(l, r, wl, wr);
        const float lv = Level(fxp::fx10::LEVEL);
        l += wl * lv, r += wr * lv;
    }
};

// 37 Ha-Dou: a reverb whose tail swims (MOD DEPTH), "wave motion". The swim
// runs at the 2 Hz measured from the hardware.
class HaDou : public Effect
{
    Room       rm_;
    Delay      d_[2]{Delay(0.05f), Delay(0.05f)};
    Lfo        lfo_;

  public:
    void Init(const Context &c) override
    {
        Effect::Init(c);
        rm_.Init(c.sr);
        lfo_.Init(c.sr);
        lfo_.SetWaveform(Oscillator::WAVE_SIN);
        lfo_.SetFreq(2.f);
    }
    void Changed(int) override
    {
        using namespace fxp::fx37;
        rm_.Set(Sr(), 0.7f + N(TIME) * 0.28f, 7000.f, Clamp(float(p_[PRE_DELAY]), 0.f, 100.f),
                Pick(kLowCutHz, p_[LOW_CUT]), Has(HIGH_CUT) ? Pick(kHighDampHz, p_[HIGH_CUT]) : 14000.f);
    }
    void Process(float &l, float &r) override
    {
        using namespace fxp::fx37;
        float wl, wr;
        rm_.Process(l, r, wl, wr);
        const float m  = lfo_.Process() * N(MOD_DEPTH);
        const float ms = 0.001f * Sr();
        d_[0].Write(wl), d_[1].Write(wr);
        // The same pitch movement the slower swim had.
        wl = d_[0].Read((12.f + 1.75f * m) * ms);
        wr = d_[1].Read((12.f - 1.75f * m) * ms);
        // A longer tail holds more energy: trim it so TIME 100 at LEVEL 100
        // stays inside the output.
        const float lv = Level(LEVEL) * (1.f - 0.6f * N(TIME) * N(TIME));
        l += wl * lv, r += wr * lv;
    }
};

// 44 SX Reverb: TIME 0-127, TONE -100..+100, TYPE picks the size.
class SxReverb : public Effect
{
    Room    rm_;
    Biquad2 tlo_, thi_;

  public:
    void Init(const Context &c) override
    {
        Effect::Init(c);
        rm_.Init(c.sr);
    }
    void Changed(int) override
    {
        using namespace fxp::fx44;
        const float size = 0.55f + 0.07f * float(p_[TYPE] < 0 ? 0 : p_[TYPE] > 5 ? 5 : p_[TYPE]);
        rm_.Set(Sr(), size + N(TIME, 127.f) * (0.985f - size), 8000.f, Clamp(float(p_[PRE_DELAY]), 0.f, 125.f), 40.f, 18000.f);
        const float t = (N(TONE) - 0.5f) * 2.f;
        tlo_.Set(Biquad::LowShelf, Sr(), 300.f, 0.7f, -t * 8.f);
        thi_.Set(Biquad::HighShelf, Sr(), 3000.f, 0.7f, t * 8.f);
    }
    void Process(float &l, float &r) override
    {
        using namespace fxp::fx44;
        float wl, wr;
        rm_.Process(l, r, wl, wr);
        tlo_.Process(wl, wr);
        thi_.Process(wl, wr);
        const float lv = Has(LEVEL) ? Level(LEVEL) : 1.f;
        l = Mix(l, wl * lv * 1.5f, N(BALANCE)), r = Mix(r, wr * lv * 1.5f, N(BALANCE));
    }
};

std::unique_ptr<Effect> MakeReverb(int id)
{
    switch(id)
    {
        case 10: return std::make_unique<Reverb>();
        case 37: return std::make_unique<HaDou>();
        case 44: return std::make_unique<SxReverb>();
        default: return nullptr;
    }
}

} // namespace sp404fx
