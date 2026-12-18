// Drive, dynamics and media: Overdrive, Distortion, WrmSaturator, Gt Amp
// Sim, Compressor, COMPRESSOR 2, 404 VinylSim, 303 VinylSim, Cassette Sim.
#include "compressor.h"
#include "fx_all.h"

namespace sp404fx {

using namespace daisysp;

namespace {

// TONE -100..+100 (0-255) as a tilt around 1 kHz, +-9 dB.
void SetTilt(Biquad2 &lo, Biquad2 &hi, float sr, float n)
{
    const float t = (n - 0.5f) * 2.f;
    lo.Set(Biquad::LowShelf, sr, 600.f, 0.7f, -t * 9.f);
    hi.Set(Biquad::HighShelf, sr, 1800.f, 0.7f, t * 9.f);
}

// Wow and flutter on a short delay: the pitch wobble of tape and vinyl.
class Wobble
{
  public:
    Delay      d[2]{Delay(0.05f), Delay(0.05f)};
    Lfo        wow, flut;

    void Init(float sr, float wow_hz, float flut_hz)
    {
        wow.Init(sr), flut.Init(sr);
        wow.SetWaveform(Oscillator::WAVE_SIN), flut.SetWaveform(Oscillator::WAVE_SIN);
        wow.SetFreq(wow_hz), flut.SetFreq(flut_hz);
    }
    void Process(float &l, float &r, float depth, float sr)
    {
        const float m = (wow.Process() * 1.2f + flut.Process() * 0.25f) * depth;
        const float t = (6.f + m * 4.f) * 0.001f * sr;
        d[0].Write(l), d[1].Write(r);
        l = d[0].Read(t), r = d[1].Read(t);
    }
};

// Crackle and hiss.
class Surface
{
  public:
    WhiteNoise n;
    Biquad2    hiss_f;
    uint32_t   seed = 22222;

    void  Init(float sr)
    {
        n.Init();
        hiss_f.Set(Biquad::BandPass, sr, 5000.f, 0.5f);
    }
    float Rand()
    {
        seed = seed * 1664525u + 1013904223u;
        return (seed >> 8) / 16777216.f;
    }
    void Add(float &l, float &r, float crackle, float hiss)
    {
        // At full: hiss around -50 dBFS, crackles up to -20 dBFS.
        float hl = n.Process() * hiss * 0.004f, hr = n.Process() * hiss * 0.004f;
        hiss_f.Process(hl, hr);
        float c = 0.f;
        if(Rand() < crackle * 0.0006f)
            c = (Rand() - 0.5f) * 0.2f * crackle;
        l += hl + c, r += hr + c;
    }
};

} // namespace

// 7 Overdrive and 8 Distortion: a gain stage and clipper with TONE.
class Drive : public Effect
{
    Overdrive od_[2];
    Biquad2   lo_, hi_, pre_;
    bool      dist_;

  public:
    explicit Drive(bool dist) : dist_(dist) {}
    void Init(const Context &c) override
    {
        Effect::Init(c);
        od_[0].Init(), od_[1].Init();
        pre_.Set(Biquad::HighPass, c.sr, dist_ ? 120.f : 60.f, 0.7071f);
    }
    void Changed(int) override
    {
        using namespace fxp::fx07; // same layout as fx08
        const float d = dist_ ? 0.45f + N(DRIVE) * 0.5f : 0.2f + N(DRIVE) * 0.55f;
        od_[0].SetDrive(d), od_[1].SetDrive(d);
        SetTilt(lo_, hi_, Sr(), N(TONE));
    }
    void Process(float &l, float &r) override
    {
        using namespace fxp::fx07;
        float wl = l, wr = r;
        pre_.Process(wl, wr);
        wl = od_[0].Process(wl), wr = od_[1].Process(wr);
        if(dist_)
            wl = SoftClip(wl * 2.f) * 0.7f, wr = SoftClip(wr * 2.f) * 0.7f;
        // DaisySP's Overdrive makes up the gain it squashes; pads sit around
        // -17 dBFS, where that would be +25 dB. Keep it near the dry level.
        const float trim = 1.f / (1.f + (dist_ ? 10.f : 12.f) * N(DRIVE));
        wl *= trim, wr *= trim;
        lo_.Process(wl, wr);
        hi_.Process(wl, wr);
        const float lv = Has(LEVEL) ? Level(LEVEL) : 0.8f;
        l = Mix(l, wl * lv, N(BALANCE)), r = Mix(r, wr * lv, N(BALANCE));
    }
};

// 11 WrmSaturator. The unit's own chain, from its parameters: a low shelf
// and a high cut ahead of the drive stage, one more filter (off as set),
// SENSE and DRIVE into the saturation, POST GAIN, then three filters after
// it, of which the panel's EQ LOW and EQ HIGH are the gains of the first
// two. As set, the lows are cut 14 dB before the drive and EQ LOW puts
// them back after it, so the bass does not swamp the saturation.
class WrmSaturator : public Effect
{
    Biquad2 plo_, phi_[2], pre1_, pst_[3];
    DcBlock dc_[2];

    static float Hz(float n) { return 20.f * std::pow(800.f, n); } // 20 Hz - 16 kHz
    void         Set(Biquad2 &b, int type, float hz, float db, float q, bool third)
    {
        switch(type)
        {
            case 1: b.Set(Biquad::LowPass, Sr(), hz, 0.7071f); break;
            case 2: b.Set(Biquad::HighPass, Sr(), hz, 0.7071f); break;
            case 3:
                if(third)
                    b.Set(Biquad::BandPass, Sr(), hz, q);
                else
                    b.Set(Biquad::LowShelf, Sr(), hz, 0.7f, db);
                break;
            case 4:
                if(third)
                    b.Set(Biquad::Peak, Sr(), hz, q, db);
                else
                    b.Set(Biquad::HighShelf, Sr(), hz, 0.7f, db);
                break;
            default: b.Set(Biquad::Peak, Sr(), 1000.f, 1.f, 0.f); // THRU
        }
    }

  public:
    void Init(const Context &c) override
    {
        Effect::Init(c);
        dc_[0].Init(c.sr), dc_[1].Init(c.sr);
    }
    void Changed(int) override
    {
        using namespace fxp::fx11;
        plo_.Set(Biquad::LowShelf, Sr(), Hz(N(LOW_FREQ)), 0.7f, Has(LOW_GAIN) ? float(p_[LOW_GAIN] - 24) : 0.f);
        for(int s = 0; s < 2; s++)
            Set(phi_[s], Has(HI_SLOPE) && p_[HI_SLOPE] > s ? 1 : 0, Hz(N(HI_FREQ)), 0.f, 0.7f, false);
        Set(pre1_, p_[PRE1_TYPE], Hz(N(PRE1_FREQ)), float(p_[PRE1_GAIN] - 24), 0.7f, false);
        Set(pst_[0], Has(PST1_TYPE) ? p_[PST1_TYPE] : 3, Hz(Has(PST1_FREQ) ? N(PST1_FREQ) : 0.345f),
            float(p_[EQ_LOW] - 24), 0.7f, false);
        Set(pst_[1], Has(PST2_TYPE) ? p_[PST2_TYPE] : 4, Hz(Has(PST2_FREQ) ? N(PST2_FREQ) : 0.784f),
            float(p_[EQ_HIGH] - 24), 0.7f, false);
        Set(pst_[2], p_[PST3_TYPE], Hz(N(PST3_FREQ)), float(p_[PST3_GAIN] - 24),
            Clamp(float(p_[PST3_Q]) * 0.1f, 0.5f, 16.f), true);
    }
    void Process(float &l, float &r) override
    {
        using namespace fxp::fx11;
        // SENSE -60..0 dB and DRIVE 0..48 dB into the stage, POST GAIN
        // -48..+12 dB out of it.
        // Where the unit's stage saturates is not known: here at half of
        // full scale, which keeps DRIVE 48 at LEVEL 100 inside the output.
        const float g    = DbToGain(float(Has(SENSE) ? p_[SENSE] - 60 : -40) + float(p_[DRIVE])) * 2.f;
        const float post = DbToGain(float(Has(POST_GAIN) ? p_[POST_GAIN] - 48 : 9));
        float       x[2] = {l, r};
        plo_.Process(x[0], x[1]);
        phi_[0].Process(x[0], x[1]), phi_[1].Process(x[0], x[1]);
        pre1_.Process(x[0], x[1]);
        for(int k = 0; k < 2; k++)
        {
            const float y = x[k] * g;
            // Asymmetric: the positive side saturates a little harder.
            x[k] = dc_[k].Process(y > 0 ? SoftClip(y * 1.1f) / 1.1f : SoftClip(y * 0.9f) / 0.9f) * post * 0.5f;
        }
        for(auto &f : pst_)
            f.Process(x[0], x[1]);
        const float lv  = Has(LEVEL) ? Level(LEVEL) : 1.f;
        const float bal = Has(BALANCE) ? N(BALANCE) : 1.f;
        l = Mix(l, x[0] * lv, bal), r = Mix(r, x[1] * lv, bal);
    }
};

// 23 Gt Amp Sim (input FX): preamp gain, a tone stack and a speaker's
// band limit.
class GtAmp : public Effect
{
    Biquad2 bass_, mid_, treb_, bright_, cab_lo_, cab_hi_;

    struct Voice
    {
        float gain;    // preamp gain at DRIVE 100
        float floor;   // preamp gain at DRIVE 0
        float bias;    // asymmetry of the clip
        float mid_hz;  // where MIDDLE works
        float scoop;   // fixed mid cut, dB
        float bright;  // fixed presence lift, dB
        float cab_lo;  // speaker low end, Hz
        float cab_hi;  // speaker top, Hz
        float trim;    // output make-up
    };
    // JC-120 clean and bright; Twin clean with a scooped middle; Boogie
    // lead; Matchless chime; Marshall crunch; Soldano high gain.
    static constexpr Voice kVoices[6] = {
        {4.f, 1.f, 0.f, 800.f, 0.f, 3.f, 70.f, 6500.f, 0.45f},
        {8.f, 1.2f, 0.05f, 500.f, -4.f, 2.f, 80.f, 5500.f, 0.35f},
        {80.f, 6.f, 0.15f, 750.f, 0.f, 1.f, 100.f, 4800.f, 0.12f},
        {25.f, 2.f, 0.1f, 1100.f, 1.f, 3.f, 90.f, 5200.f, 0.18f},
        {45.f, 3.f, 0.1f, 650.f, 2.f, 1.f, 90.f, 4600.f, 0.14f},
        {120.f, 10.f, 0.2f, 700.f, -2.f, 2.f, 100.f, 4400.f, 0.1f},
    };
    const Voice &V() const
    {
        const int t = p_[fxp::fx23::AMP_TYPE_2]; // the six the unit shows
        return kVoices[t < 0 ? 0 : t > 5 ? 5 : t];
    }

  public:
    void Changed(int) override
    {
        using namespace fxp::fx23;
        const Voice &v = V();
        // BASS, MIDDLE, TREBLE run 64-191 around 128: -100..+100, +-10 dB.
        const auto tone = [this](int i) { return Has(i) ? Clamp(float(p_[i] - 128) / 63.f, -1.f, 1.f) * 10.f : 0.f; };
        bass_.Set(Biquad::LowShelf, Sr(), 120.f, 0.7f, tone(BASS));
        mid_.Set(Biquad::Peak, Sr(), v.mid_hz, 0.8f, tone(MIDDLE) + v.scoop);
        treb_.Set(Biquad::HighShelf, Sr(), 2500.f, 0.7f, tone(TREBLE));
        bright_.Set(Biquad::Peak, Sr(), 4000.f, 1.f, v.bright + N(PRESENCE) * 8.f);
        cab_lo_.Set(Biquad::HighPass, Sr(), v.cab_lo, 0.7071f);
        cab_hi_.Set(Biquad::LowPass, Sr(), v.cab_hi, 0.9f);
    }
    void Process(float &l, float &r) override
    {
        using namespace fxp::fx23;
        const Voice &v = V();
        const float  g = v.floor * std::pow(v.gain / v.floor, N(DRIVE, 180.f)); // DRIVE runs 0-180
        const float  b = v.bias, off = SoftClip(b);
        float        wl = SoftClip(l * g + b) - off, wr = SoftClip(r * g + b) - off;
        bass_.Process(wl, wr), mid_.Process(wl, wr), treb_.Process(wl, wr), bright_.Process(wl, wr);
        cab_lo_.Process(wl, wr), cab_hi_.Process(wl, wr); // the speaker
        const float lv = (Has(LEVEL) ? Level(LEVEL) : 0.8f) * (p_[MASTER] ? 0.3f + N(MASTER) : 1.f);
        l = wl * lv * v.trim, r = wr * lv * v.trim;
    }
};

// 28 Compressor and 29 COMPRESSOR 2 (DaisySP's Compressor). SUSTAIN lowers
// the threshold, ATTACK 0.1-80 ms, RATIO 1:1 - 20:1.
class Comp : public Effect
{
    Compressor c_[2];
    Biquad2    lo_, hi_;
    bool       two_;

  public:
    explicit Comp(bool two) : two_(two) {}
    void Init(const Context &c) override
    {
        Effect::Init(c);
        c_[0].Init(c.sr), c_[1].Init(c.sr);
    }
    void Changed(int) override
    {
        using namespace fxp::fx28; // SUSTAIN, ATTACK, LEVEL, RATIO as fx29
        for(auto &c : c_)
        {
            c.SetThreshold(-N(SUSTAIN) * 40.f);
            // MODE LIMIT: a limiter at the same threshold.
            const bool limit = p_[two_ ? int(fxp::fx29::MODE) : int(fxp::fx28::MODE)] != 0;
            c.SetRatio(limit ? 40.f : 1.f + N(RATIO) * 19.f);
            c.SetAttack(0.0001f + N(ATTACK) * 0.08f);
            c.SetRelease(0.15f);
            c.AutoMakeup(false);
            // Half the reduction at threshold, at most 6 dB.
            const float thr = -N(SUSTAIN) * 40.f, ratio = limit ? 40.f : 1.f + N(RATIO) * 19.f;
            c.SetMakeup(std::fmin(std::fabs(thr - thr / ratio) * 0.5f, 6.f));
        }
        if(two_)
            SetTilt(lo_, hi_, Sr(), N(fxp::fx29::TONE));
    }
    void Process(float &l, float &r) override
    {
        using namespace fxp::fx28;
        // Linked: both sides follow the louder one.
        const float key = std::fabs(l) > std::fabs(r) ? l : r;
        c_[0].Process(key);
        l = c_[0].Apply(l), r = c_[0].Apply(r);
        if(two_)
        {
            // The tilt's boost comes off the level, so neither end of TONE
            // runs hotter than the center.
            const float trim = DbToGain(-std::fabs(N(fxp::fx29::TONE) - 0.5f) * 18.f);
            lo_.Process(l, r), hi_.Process(l, r);
            l *= trim, r *= trim;
        }
        if(Has(LEVEL))
            l *= Level(LEVEL), r *= Level(LEVEL);
    }
};

// 31 404 VinylSim: the SP-404's record: band limit (FREQUENCY), surface
// noise, wow and flutter, distortion.
class Vinyl404 : public Effect
{
    Wobble  wob_;
    Surface surf_;
    Biquad2 bw_lo_, bw_hi_;
    float   turn_ = 0.f, tick_ = 0.f;

  public:
    void Init(const Context &c) override
    {
        Effect::Init(c);
        wob_.Init(c.sr, 0.55f, 7.f);
        surf_.Init(c.sr);
    }
    void Changed(int) override
    {
        using namespace fxp::fx31;
        bw_lo_.Set(Biquad::HighPass, Sr(), 20.f + (1.f - N(FREQUENCY)) * 180.f, 0.7071f);
        bw_hi_.Set(Biquad::LowPass, Sr(), ExpMap(N(FREQUENCY), 2500.f, 18000.f), 0.7071f);
    }
    void Process(float &l, float &r) override
    {
        using namespace fxp::fx31;
        float wl = l, wr = r;
        wob_.Process(wl, wr, N(WOW_FLUT), Sr());
        const float d = 1.f + N(DIST) * 6.f;
        wl = SoftClip(wl * d) / d * 1.2f, wr = SoftClip(wr * d) / d * 1.2f;
        bw_lo_.Process(wl, wr);
        bw_hi_.Process(wl, wr);
        surf_.Add(wl, wr, N(NOISE), N(NOISE) * 0.5f);
        // DISC TYPE: a scratch that comes round once a turn, at 33 1/3 (LP),
        // 45 (EP) or 78 rpm (SP).
        static const float kTurn[3] = {1.8f, 1.3333f, 0.7692f};
        turn_ += 1.f / (kTurn[p_[DISC_TYPE] < 0 ? 0 : p_[DISC_TYPE] > 2 ? 2 : p_[DISC_TYPE]] * Sr());
        if(turn_ >= 1.f)
            turn_ -= 1.f, tick_ = 0.05f * N(NOISE);
        wl += tick_, wr += tick_;
        tick_ *= -0.7f;
        const float bal = Has(BALANCE) ? N(BALANCE) : 1.f;
        l = Mix(l, wl, bal), r = Mix(r, wr, bal);
    }
};

// 32 303 VinylSim: the SP-303's vinyl sim: squashed (COMP), noisy, wobbly.
class Vinyl303 : public Effect
{
    Wobble     wob_;
    Surface    surf_;
    Compressor c_;
    Biquad2    bw_;

  public:
    void Init(const Context &c) override
    {
        Effect::Init(c);
        wob_.Init(c.sr, 0.5f, 6.5f);
        surf_.Init(c.sr);
        c_.Init(c.sr);
        bw_.Set(Biquad::LowPass, c.sr, 9000.f, 0.8f);
    }
    void Changed(int) override
    {
        using namespace fxp::fx32;
        c_.SetThreshold(-N(COMP) * 30.f);
        c_.SetRatio(1.f + N(COMP) * 7.f);
        c_.SetAttack(0.005f), c_.SetRelease(0.1f);
        c_.AutoMakeup(false);
        c_.SetMakeup(N(COMP) * 6.f);
    }
    void Process(float &l, float &r) override
    {
        using namespace fxp::fx32;
        float wl = l, wr = r;
        c_.Process((wl + wr) * 0.5f);
        wl = c_.Apply(wl), wr = c_.Apply(wr);
        wob_.Process(wl, wr, N(WOW_FLUT), Sr());
        bw_.Process(wl, wr);
        surf_.Add(wl, wr, N(NOISE), N(NOISE) * 0.3f);
        const float lv  = Has(LEVEL) ? Level(LEVEL) : 1.f;
        const float bal = Has(BALANCE) ? N(BALANCE) : 1.f;
        l = Mix(l, wl * lv, bal), r = Mix(r, wr * lv, bal);
    }
};

// 39 Cassette Sim: tape hiss (HISS), age 0-60 years (loses highs, more
// wobble), TONE, saturation, CATCH (occasional drop-outs).
class Cassette : public Effect
{
    Wobble   wob_;
    Surface  surf_;
    Biquad2  age_, lo_, hi_;
    Smooth   drop_;
    uint32_t seed_ = 1;

  public:
    void Init(const Context &c) override
    {
        Effect::Init(c);
        wob_.Init(c.sr, 0.8f, 9.f);
        surf_.Init(c.sr);
        drop_.Init(c.sr, 30.f);
        drop_.Reset(1.f);
    }
    void Changed(int) override
    {
        using namespace fxp::fx39;
        age_.Set(Biquad::LowPass, Sr(), 16000.f - N(AGE) * 12000.f, 0.7071f);
        SetTilt(lo_, hi_, Sr(), N(TONE) * 0.5f); // TONE 0-100: duller below 100
    }
    void Process(float &l, float &r) override
    {
        using namespace fxp::fx39;
        float wl = l, wr = r;
        wob_.Process(wl, wr, N(WOW_FLUT) + N(AGE) * 0.3f, Sr());
        const float d = 1.f + N(DRIVE) * 5.f;
        wl = SoftClip(wl * d) / d * 1.1f, wr = SoftClip(wr * d) / d * 1.1f;
        age_.Process(wl, wr);
        lo_.Process(wl, wr), hi_.Process(wl, wr);
        seed_ = seed_ * 1664525u + 1013904223u;
        if((seed_ >> 12) % 48000 < unsigned(N(CATCH) * 3.f))
            drop_.Reset(0.3f);
        drop_.Set(1.f);
        const float g = drop_.Next();
        wl *= g, wr *= g;
        surf_.Add(wl, wr, 0.f, N(HISS) * 2.f);
        const float bal = Has(BALANCE) ? N(BALANCE) : 1.f;
        l = Mix(l, wl, bal), r = Mix(r, wr, bal);
    }
};

std::unique_ptr<Effect> MakeDrive(int id)
{
    switch(id)
    {
        case 7: return std::make_unique<Drive>(false);
        case 8: return std::make_unique<Drive>(true);
        case 11: return std::make_unique<WrmSaturator>();
        case 23: return std::make_unique<GtAmp>();
        case 28: return std::make_unique<Comp>(false);
        case 29: return std::make_unique<Comp>(true);
        case 31: return std::make_unique<Vinyl404>();
        case 32: return std::make_unique<Vinyl303>();
        case 39: return std::make_unique<Cassette>();
        default: return nullptr;
    }
}

} // namespace sp404fx
