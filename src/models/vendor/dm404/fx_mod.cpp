// Modulation: Phaser, Flanger, Chorus, JUNO Chorus, Tremolo/Pan, Ring Mod,
// Slicer, To-Gu-Ro, Stopper, Downer.
#include "fx_all.h"

namespace sp404fx {

using namespace daisysp;

namespace {

#include "slicer_tables.inc"

// RATE on the phaser/flanger: 4 bars down to 0.016 bars per cycle.
float BarsRate(float n, float beat)
{
    const float bars = 4.f - n * 3.984f;
    return 1.f / (bars * 4.f * beat);
}

} // namespace

// 5 Phaser (DaisySP Phaser). MANUAL is the centre frequency.
class Phaser : public Effect
{
    daisysp::Phaser ph_[2];

  public:
    void Init(const Context &c) override
    {
        Effect::Init(c);
        ph_[0].Init(c.sr), ph_[1].Init(c.sr);
    }
    void Changed(int) override
    {
        using namespace fxp::fx05;
        // TYPE: 4, 8 or 12 stages, or BI-PHASE (two). One engine per four
        // stages; Process() divides by their number, since they are summed.
        const int poles[] = {1, 2, 3, 2};
        for(int k = 0; k < 2; k++)
        {
            ph_[k].SetPoles(poles[p_[TYPE] & 3]);
            ph_[k].SetLfoDepth(N(DEPTH));
            ph_[k].SetLfoFreq(p_[SYNC] ? BarsRate(N(RATE), ctx_->Beat()) * (k ? 1.02f : 1.f)
                                       : ExpMap(N(RATE), 0.05f, 10.f));
            ph_[k].SetFreq(ExpMap(N(MANUAL), 100.f, 6000.f));
            ph_[k].SetFeedback(N(RESONANCE) * 0.9f);
        }
    }
    void Process(float &l, float &r) override
    {
        using namespace fxp::fx05;
        const float bal = Has(BALANCE) ? N(BALANCE) : 0.5f;
        const int   poles[] = {1, 2, 3, 2};
        const float trim    = 1.f / ((1.f + 1.5f * N(RESONANCE)) * float(poles[p_[TYPE] & 3]));
        l = Mix(l, ph_[0].Process(l) * trim, bal), r = Mix(r, ph_[1].Process(r) * trim, bal);
    }
};

// 6 Flanger (DaisySP Flanger).
class Flanger : public Effect
{
    daisysp::Flanger fl_[2];
    Biquad2          lowcut_;

  public:
    void Init(const Context &c) override
    {
        Effect::Init(c);
        fl_[0].Init(c.sr), fl_[1].Init(c.sr);
    }
    void Changed(int) override
    {
        using namespace fxp::fx06;
        for(int k = 0; k < 2; k++)
        {
            fl_[k].SetLfoDepth(N(DEPTH));
            fl_[k].SetLfoFreq(p_[SYNC] ? BarsRate(N(RATE), ctx_->Beat()) * (k ? 1.03f : 1.f)
                                       : ExpMap(N(RATE), 0.05f, 10.f));
            fl_[k].SetDelay(0.05f + N(MANUAL) * 0.9f);
            fl_[k].SetFeedback(N(RESONANCE) * 0.9f);
        }
        lowcut_.Set(Biquad::HighPass, Sr(), ExpMap(N(LOW_CUT_F), 20.f, 800.f), 0.7071f);
    }
    void Process(float &l, float &r) override
    {
        using namespace fxp::fx06;
        float wl = l, wr = r;
        lowcut_.Process(wl, wr);
        wl = fl_[0].Process(wl), wr = fl_[1].Process(wr);
        const float bal = Has(BALANCE) ? N(BALANCE) : 0.5f;
        l = Mix(l, wl, bal), r = Mix(r, wr, bal);
    }
};

// 14 Chorus (DaisySP Chorus, stereo). RATE shows as a period, 0.33-2.30 s.
class Chorus : public Effect
{
    daisysp::Chorus ch_;
    Biquad2         lo_, hi_;

  public:
    void Init(const Context &c) override
    {
        Effect::Init(c);
        ch_.Init(c.sr);
    }
    void Changed(int) override
    {
        using namespace fxp::fx14;
        ch_.SetLfoFreq(1.f / (0.33f + N(RATE) * 1.97f));
        ch_.SetLfoDepth(0.1f + N(DEPTH) * 0.9f);
        ch_.SetDelayMs(8.f);
        lo_.Set(Biquad::LowShelf, Sr(), 250.f, 0.7f, EqDb(EQ_LOW));
        hi_.Set(Biquad::HighShelf, Sr(), 4000.f, 0.7f, EqDb(EQ_HIGH));
    }
    void Process(float &l, float &r) override
    {
        using namespace fxp::fx14;
        ch_.Process((l + r) * 0.5f);
        // DaisySP's chorus outputs the delayed voice at about -6 dB.
        float wl = ch_.GetLeft() * 2.f, wr = ch_.GetRight() * 2.f;
        lo_.Process(wl, wr);
        hi_.Process(wl, wr);
        const float lv = Has(LEVEL) ? Level(LEVEL) : 1.f;
        l = Mix(l, wl * lv, N(BALANCE)), r = Mix(r, wr * lv, N(BALANCE));
    }
};

// 15 JUNO Chorus: the Juno-60 modes I, II, I+II and the JX-1's two, with the
// BBD's hiss (NOISE).
class JunoChorus : public Effect
{
    Delay      d_[2]{Delay(0.05f), Delay(0.05f)};
    Lfo        lfo_;
    WhiteNoise noise_;
    Biquad2    bbd_;

  public:
    void Init(const Context &c) override
    {
        Effect::Init(c);
        lfo_.Init(c.sr);
        lfo_.SetWaveform(Oscillator::WAVE_TRI);
        noise_.Init();
        bbd_.Set(Biquad::LowPass, c.sr, 9000.f, 0.7071f);
    }
    void Changed(int) override
    {
        // Mode: rate (Hz) and depth (ms).
        static const float rate[5]  = {0.513f, 0.863f, 9.75f, 0.4f, 0.6f};
        static const float depth[5] = {1.85f, 1.85f, 0.3f, 2.5f, 3.2f};
        const int          m        = p_[fxp::fx15::MODE] % 5;
        lfo_.SetFreq(rate[m]);
        depth_ = depth[m];
    }
    void Process(float &l, float &r) override
    {
        using namespace fxp::fx15;
        const float m   = lfo_.Process();
        const float ms  = 0.001f * Sr();
        const float n   = noise_.Process() * N(NOISE) * 0.004f;
        const float in  = (l + r) * 0.5f;
        d_[0].Write(in + n), d_[1].Write(in + n);
        float wl = d_[0].Read((3.5f + depth_ * m) * ms);
        float wr = d_[1].Read((3.5f - depth_ * m) * ms);
        bbd_.Process(wl, wr);
        const float lv = Has(LEVEL) ? Level(LEVEL) : 1.f;
        l = Mix(l, (l + wl) * 0.5f * lv * 1.4f, N(BALANCE));
        r = Mix(r, (r + wr) * 0.5f * lv * 1.4f, N(BALANCE));
    }

  private:
    float depth_ = 1.85f;
};

// 16 Tremolo/Pan: TYPE 0 tremolo, 1 auto-pan; RATE 1 - 0.01 bars.
class TremoloPan : public Effect
{
    Lfo        lfo_;
    Biquad2    lo_, hi_;

  public:
    void Init(const Context &c) override
    {
        Effect::Init(c);
        lfo_.Init(c.sr);
    }
    void Changed(int) override
    {
        using namespace fxp::fx16;
        const uint8_t w[] = {Oscillator::WAVE_TRI, Oscillator::WAVE_SQUARE, Oscillator::WAVE_SIN,
                             Oscillator::WAVE_SAW, Oscillator::WAVE_RAMP};
        // TRP (5) is a triangle clipped flat at its ends.
        lfo_.SetWaveform(w[p_[WAVE] == 5 ? 0 : p_[WAVE] % 5]);
        const float bars = ScaleAt(kRateBars, p_[RATE], true);
        lfo_.SetFreq(!Has(SYNC) || p_[SYNC] ? 1.f / (bars * 4.f * ctx_->Beat()) // RATE shows in bars
                                            : ExpMap(N(RATE), 0.05f, 20.f));
        lo_.Set(Biquad::LowShelf, Sr(), 250.f, 0.7f, EqDb(EQ_LOW));
        hi_.Set(Biquad::HighShelf, Sr(), 4000.f, 0.7f, EqDb(EQ_HIGH));
    }
    void Process(float &l, float &r) override
    {
        using namespace fxp::fx16;
        float       w = lfo_.Process();
        if(p_[WAVE] == 5)
            w = Clamp(w * 2.f, -1.f, 1.f);
        const float m = w * N(DEPTH); // -depth..depth
        if(p_[TYPE] == 0)
        {
            const float g = 1.f - (m * 0.5f + N(DEPTH) * 0.5f);
            l *= g, r *= g;
        }
        else
        {
            const float pan = 0.5f + m * 0.5f;
            l *= std::sqrt(1.f - pan) * 1.41f, r *= std::sqrt(pan) * 1.41f;
        }
        lo_.Process(l, r);
        hi_.Process(l, r);
        if(Has(LEVEL))
            l *= Level(LEVEL), r *= Level(LEVEL);
    }
};

// 21 Ring Mod: a sine carrier, FREQUENCY 0-100 (display) over 20 Hz-2 kHz,
// raised by the input's envelope (SENS).
class RingMod : public Effect
{
    Lfo        car_;
    float      env_ = 0.f;
    Biquad2    lo_, hi_;

  public:
    void Init(const Context &c) override
    {
        Effect::Init(c);
        car_.Init(c.sr);
        car_.SetWaveform(Oscillator::WAVE_SIN);
    }
    void Changed(int) override
    {
        using namespace fxp::fx21;
        lo_.Set(Biquad::LowShelf, Sr(), 250.f, 0.7f, EqDb(EQ_LOW));
        hi_.Set(Biquad::HighShelf, Sr(), 4000.f, 0.7f, EqDb(EQ_HIGH));
    }
    void Process(float &l, float &r) override
    {
        using namespace fxp::fx21;
        const float a = std::fabs(l) + std::fabs(r);
        env_ += (a > env_ ? 0.01f : 0.0005f) * (a - env_);
        const float f = ExpMap(Clamp(N(FREQUENCY) + (p_[POLARITY] ? -1.f : 1.f) * env_ * N(SENS), 0.f, 1.f),
                               20.f, 2000.f);
        car_.SetFreq(f);
        const float c  = car_.Process();
        float       wl = l * c, wr = r * c;
        lo_.Process(wl, wr);
        hi_.Process(wl, wr);
        const float lv = Has(LEVEL) ? Level(LEVEL) : 1.f;
        l = Mix(l, wl * lv, N(BALANCE)), r = Mix(r, wr * lv, N(BALANCE));
    }
};

// 26 Slicer: the 32 level patterns measured from the hardware
// (src/dsp/slicer_tables.inc). Each measured row holds three turns of its
// 16-step pattern, so point k of one turn is row[43 k mod 128]: 8 points a
// step, with the unit's own edge slopes. SPEED is the time the pattern takes:
// a note length with SYNC on (measured at 90 BPM), the measured curve off.
// SHUFFLE delays the even steps; MODE SLASH closes before every step.
class Slicer : public Effect
{
    double pos_ = 0.0; // in steps
    Smooth g_;

  public:
    void Init(const Context &c) override
    {
        Effect::Init(c);
        g_.Init(c.sr, 0.3f);
        g_.Reset(1.f);
    }
    void Engage() override { pos_ = 0.0; }
    void Process(float &l, float &r) override
    {
        using namespace fxp::fx26;
        // The measured free-running curve reads 19.73 where three turns of
        // the pattern take 1.221 s.
        const float pattern_s = !Has(SYNC) || p_[SYNC]
                                    ? Note22(N(SPEED)) * ctx_->Beat()
                                    : 19.7297297f * 1.221f / 3.f / Curve(SLICER_SPEED_SYNC_OFF, N(SPEED));
        pos_ += 16.0 / (double(pattern_s) * Sr());
        if(pos_ >= 16.0)
            pos_ -= 16.0 * std::floor(pos_ / 16.0);
        // SHUFFLE delays the even-numbered steps (2, 4, ...) by up to half a step.
        const double pair  = std::floor(pos_ / 2.0) * 2.0;
        const double split = 1.0 + 0.5 * N(SHUFFLE);
        const double into  = pos_ - pair;
        const bool   late  = into >= split;
        const int    step  = int(pair) + (late ? 1 : 0);
        const float  frac  = float(late ? (into - split) / (2.0 - split) : into / split);
        const int    pat   = p_[PATTERN] & 31;
        const float  at    = (step + frac) * 8.f;
        const int    k     = int(at) & 127;
        const float  a     = SLICER_ENVELOPES[pat][(43 * k) & 127];
        float        level = a + (SLICER_ENVELOPES[pat][(43 * (k + 1)) & 127] - a) * (at - std::floor(at));
        level = Clamp((level - SLICER_ENVELOPE_MIN[pat]) / (SLICER_ENVELOPE_MAX[pat] - SLICER_ENVELOPE_MIN[pat]),
                      0.f, 1.f);
        if(p_[MODE] && frac >= 0.85f)
            level = 0.f;
        const float depth = Curve(SLICER_DEPTH, N(DEPTH));
        g_.Set(1.f - depth + depth * level);
        const float g = g_.Next();
        l *= g, r *= g;
        if(Has(LEVEL))
            l *= Level(LEVEL), r *= Level(LEVEL);
    }

  private:
    // A measured curve of 128 points read at 0..1.
    static float Curve(const float (&table)[128], float n)
    {
        const float x = Clamp(n, 0.f, 1.f) * 127.f;
        const int   i = x >= 126.f ? 126 : int(x);
        return table[i] + (table[i + 1] - table[i]) * (x - float(i));
    }
};

// 38 To-Gu-Ro, "coil": the playback speed swings around normal at RATE, by
// DEPTH, like a record being slowed and let go again. While it runs slow,
// FLT MOD takes the highs away and AMP MOD the level (Roland's description
// of the same effect on the GAIA-2).
class ToGuRo : public Effect
{
    Delay  d_[2]{Delay(8.f), Delay(8.f)};
    Svf    f_[2];
    double ph_ = 0.0;
    Smooth depth_;

  public:
    void Init(const Context &c) override
    {
        Effect::Init(c);
        f_[0].Init(c.sr), f_[1].Init(c.sr);
        depth_.Init(c.sr, 50.f);
    }
    void Changed(int i) override
    {
        depth_.Set(N(fxp::fx38::DEPTH));
        if(i < 0)
            depth_.Reset(N(fxp::fx38::DEPTH));
    }
    void Process(float &l, float &r) override
    {
        using namespace fxp::fx38;
        static const float kBeats[9] = {8.f, 4.f, 2.f, 1.f, 0.5f, 0.25f, 0.125f, 0.0625f, 0.03125f};
        const float rate = p_[SYNC] ? 1.f / (kBeats[int(N(RATE) * 8.f + 0.5f)] * ctx_->Beat())
                                    : ExpMap(N(RATE), 0.05f, 10.f);
        ph_ += double(rate) / Sr();
        if(ph_ >= 1.0)
            ph_ -= 1.0;
        // A delay that swells and shrinks once a cycle: the speed heard is
        // 1 - its slope, so it swings between 1 - DEPTH and 1 + DEPTH.
        const float kPi   = 3.14159265f;
        const float swing = std::fmin(depth_.Next() / (kPi * rate), 7.f); // seconds
        const float depth = swing * kPi * rate;
        const float speed = 1.f - depth * std::sin(2.f * kPi * float(ph_));
        const float dly   = swing * Sr() * (0.5f - 0.5f * std::cos(2.f * kPi * float(ph_))) + 2.f;
        d_[0].Write(l), d_[1].Write(r);
        float       x[2] = {d_[0].Read(dly), d_[1].Read(dly)};
        const float slow = Clamp(1.f - speed, 0.f, 1.f);
        const float fc   = ExpMap(1.f - N(FLT_MOD) * slow, 200.f, 18000.f);
        const float g    = 1.f - N(AMP_MOD) * slow;
        for(int k = 0; k < 2; k++)
        {
            f_[k].SetFreq(fc), f_[k].SetRes(N(RESONANCE) * 0.8f);
            f_[k].Process(x[k]);
            x[k] = f_[k].Low() * g;
        }
        l = x[0], r = x[1];
    }
};

// 24 Stopper: the turntable stop. The speed and cutoff fall over RATE
// (4/1 - 1/64), by DEPTH. With HOLD on (the unit's setting) it then stays
// stopped. With HOLD off it lets go and stops again every RATE; switching
// HOLD back on starts one more stop and holds it.
class Stopper : public Effect
{
    Delay   d_[2]{Delay(4.f), Delay(4.f)};
    double  read_ = 0.0, speed_ = 1.0;
    float   t_    = 0.f;
    int     hold_ = -1;
    Svf     f_[2];
    Declick dc_;

    void Restart() { t_ = 0.f, read_ = 0.0, speed_ = 1.0; }

  public:
    void Init(const Context &c) override
    {
        Effect::Init(c);
        f_[0].Init(c.sr), f_[1].Init(c.sr);
        dc_.Init(c.sr, 5.f);
    }
    void Engage() override { Restart(); }
    void Process(float &l, float &r) override
    {
        using namespace fxp::fx24;
        static const float kRate[9] = {16.f, 8.f, 4.f, 2.f, 1.f, 0.5f, 0.25f, 0.125f, 0.0625f};
        const float        len      = kRate[p_[RATE] % 9] * ctx_->Beat() * Sr();
        const int          hold     = p_[HOLD] != 0;
        if(hold != hold_)
        {
            if(hold_ >= 0)
                Restart(), dc_.Jump();
            hold_ = hold;
        }
        if(t_ >= len && !hold)
            Restart(), dc_.Jump();
        const float prog   = Clamp(t_ / len, 0.f, 1.f);
        if(t_ < len)
            t_ += 1.f;
        const float target = 1.f - prog * (0.2f + 0.8f * N(DEPTH));
        speed_ += (target - speed_) * 0.001;
        // Read slower than we write: the lag grows as the speed falls.
        read_ += 1.0 - speed_;
        if(read_ > d_[0].Size() - 16)
            read_ = d_[0].Size() - 16;
        d_[0].Write(l), d_[1].Write(r);
        float       x[2] = {d_[0].Read(float(read_) + 1.f), d_[1].Read(float(read_) + 1.f)};
        // FLT MOD: how far the cutoff follows the speed down; AMP MOD: how
        // far the level does. The last of the stop fades out either way.
        const float slow = 1.f - float(speed_);
        const float fc   = ExpMap(1.f - N(FLT_MOD) * slow, 200.f, 18000.f);
        const float g    = (1.f - N(AMP_MOD) * slow) * float(speed_ > 0.02 ? 1.0 : speed_ * 50.0);
        for(int k = 0; k < 2; k++)
        {
            f_[k].SetFreq(fc), f_[k].SetRes(N(RESONANCE) * 0.8f);
            f_[k].Process(x[k]);
            x[k] = f_[k].Low() * g;
        }
        l = x[0], r = x[1];
        dc_.Process(l, r);
    }
};

// 25 Downer: pitch and filter sweep down over RATE (2/1 - 1/32), repeating.
class Downer : public Effect
{
    PitchShifter ps_[2];
    Svf          f_[2];
    double       pos_ = 0.0;

  public:
    void Init(const Context &c) override
    {
        Effect::Init(c);
        ps_[0].Init(c.sr), ps_[1].Init(c.sr);
        f_[0].Init(c.sr), f_[1].Init(c.sr);
    }
    void Engage() override { pos_ = 0.0; }
    void Process(float &l, float &r) override
    {
        using namespace fxp::fx25;
        static const float kRate[7] = {8.f, 4.f, 2.f, 1.f, 0.5f, 0.25f, 0.125f};
        const float        len      = kRate[p_[RATE] % 7] * ctx_->Beat();
        pos_ += 1.0 / (len * Sr());
        if(pos_ >= 1.0)
            pos_ -= 1.0;
        const float fall = float(pos_) * N(DEPTH);
        const float semi = p_[PITCH] ? 0.f : -fall * 24.f;
        float       x[2] = {l, r};
        for(int k = 0; k < 2; k++)
        {
            ps_[k].SetTransposition(semi);
            x[k] = ps_[k].Process(x[k]);
            f_[k].SetFreq(ExpMap(1.f - fall * N(FILTER), 150.f, 18000.f));
            f_[k].SetRes(N(RESONANCE) * 0.8f);
            f_[k].Process(x[k]);
            x[k] = f_[k].Low();
        }
        l = x[0], r = x[1];
    }
};

std::unique_ptr<Effect> MakeMod(int id)
{
    switch(id)
    {
        case 5: return std::make_unique<Phaser>();
        case 6: return std::make_unique<Flanger>();
        case 14: return std::make_unique<Chorus>();
        case 15: return std::make_unique<JunoChorus>();
        case 16: return std::make_unique<TremoloPan>();
        case 21: return std::make_unique<RingMod>();
        case 24: return std::make_unique<Stopper>();
        case 25: return std::make_unique<Downer>();
        case 26: return std::make_unique<Slicer>();
        case 38: return std::make_unique<ToGuRo>();
        default: return nullptr;
    }
}

} // namespace sp404fx
