// Filters and EQs: Filter+Drive, Isolator, Super Filter, Equalizer, Wah,
// Crusher, Lo-fi, SBF.
//
// Value scales follow what the firmware displays for each knob (README.md).
#include "fx.h"
#include "fx_all.h"

namespace sp404fx {

using namespace daisysp;

// 1 Filter+Drive: a resonant filter after a drive stage, with a low boost.
// CUTOFF 0-255 = 20 Hz-16 kHz (exponential), FLT TYPE 0 HPF / 1 LPF.
class FilterDrive : public Effect
{
    using P = Effect;
    Svf    f_[2];
    Biquad2 low_;
    Smooth cut_, res_, drive_;

  public:
    void Init(const Context &c) override
    {
        P::Init(c);
        for(auto &f : f_)
            f.Init(c.sr);
        cut_.Init(c.sr), res_.Init(c.sr), drive_.Init(c.sr);
    }
    void Changed(int i) override
    {
        using namespace fxp::fx01;
        cut_.Set(ExpMap(N(CUTOFF), 20.f, 16000.f));
        res_.Set(N(RESONANCE) * 0.95f);
        drive_.Set(N(DRIVE));
        if(i < 0 || i == LOW_FREQ || i == LOW_GAIN)
            low_.Set(Biquad::LowShelf, Sr(), ExpMap(N(LOW_FREQ), 20.f, 16000.f), 0.7f,
                     Has(LOW_GAIN) ? float(p_[LOW_GAIN] - 24) : 0.f);
        if(i < 0)
            cut_.Reset(ExpMap(N(CUTOFF), 20.f, 16000.f)), res_.Reset(N(RESONANCE) * 0.95f);
    }
    void Process(float &l, float &r) override
    {
        using namespace fxp::fx01;
        const float c = cut_.Next(), q = res_.Next(), d = drive_.Next();
        const float pre = 1.f + d * 24.f, post = 1.f / (1.f + d * 3.f);
        float       x[2] = {l, r};
        for(int k = 0; k < 2; k++)
        {
            f_[k].SetFreq(c);
            f_[k].SetRes(q);
            f_[k].Process(SoftClip(x[k] * pre) * post);
            x[k] = p_[FLT_TYPE] == 0 ? f_[k].High() : f_[k].Low();
        }
        low_.Process(x[0], x[1]);
        const float lv = Has(LEVEL) ? Level(LEVEL) : 1.f;
        l = x[0] * lv, r = x[1] * lv;
    }
};

// 3 Isolator: three-band kill EQ. 0 = -INF, the middle 0 dB, 255 = +12 dB.
class Isolator : public Effect
{
    Biquad lo_[2][2], hi_[2][2]; // 4th-order Linkwitz-Riley splits
    Smooth g_[3];

    // The unit's own scale (kIsoDb).
    float Gain(int i) const
    {
        return p_[i] > 0 ? DbToGain(ScaleAt(kIsoDb, p_[i], false)) : 0.f;
    }

  public:
    void Init(const Context &c) override
    {
        Effect::Init(c);
        for(int k = 0; k < 2; k++)
            for(int s = 0; s < 2; s++)
            {
                lo_[k][s].Set(Biquad::LowPass, c.sr, 250.f, 0.7071f);
                hi_[k][s].Set(Biquad::HighPass, c.sr, 2500.f, 0.7071f);
            }
        for(auto &g : g_)
            g.Init(c.sr, 15.f), g.Reset(1.f);
    }
    void Changed(int) override
    {
        using namespace fxp::fx03;
        g_[0].Set(Gain(LOW)), g_[1].Set(Gain(MID)), g_[2].Set(Gain(HIGH));
    }
    void Process(float &l, float &r) override
    {
        const float gl = g_[0].Next(), gm = g_[1].Next(), gh = g_[2].Next();
        float      *x[2] = {&l, &r};
        for(int k = 0; k < 2; k++)
        {
            const float in  = *x[k];
            const float low = lo_[k][1].Process(lo_[k][0].Process(in));
            const float hig = hi_[k][1].Process(hi_[k][0].Process(in));
            const float mid = in - low - hig;
            *x[k]           = low * gl + mid * gm + hig * gh;
        }
    }
};

// 34 Super Filter: LPF/BPF/HPF at 12, 24 or 36 dB an octave, FLT GAIN, and
// an LFO on the cutoff. ATTACK is how fast the cutoff follows the square
// and saw waves' jumps (Roland's description of the effect on its synths).
class SuperFilter : public Effect
{
    Svf        f_[2][3];
    Lfo        lfo_;
    Smooth     cut_, res_;
    float      mod_ = 0.f;

  public:
    void Init(const Context &c) override
    {
        Effect::Init(c);
        for(auto &a : f_)
            for(auto &f : a)
                f.Init(c.sr);
        lfo_.Init(c.sr);
        cut_.Init(c.sr), res_.Init(c.sr);
    }
    void Changed(int) override
    {
        using namespace fxp::fx34;
        cut_.Set(N(CUTOFF)), res_.Set(N(RESONANCE));
        const int wave[] = {Oscillator::WAVE_TRI, Oscillator::WAVE_SQUARE, Oscillator::WAVE_SIN,
                            Oscillator::WAVE_SAW, Oscillator::WAVE_RAMP};
        lfo_.SetWaveform(uint8_t(wave[p_[MOD_WAVE] % 5]));
        lfo_.SetFreq(p_[SYNC] ? 1.f / (Note22(N(RATE)) * ctx_->Beat()) : ExpMap(N(RATE), 0.05f, 20.f));
    }
    void Process(float &l, float &r) override
    {
        using namespace fxp::fx34;
        float m = !Has(MOD_SW) || p_[MOD_SW] ? lfo_.Process() * N(DEPTH) * 0.5f : 0.f;
        const int w = p_[MOD_WAVE] % 5;
        if(Has(ATTACK) && (w == 1 || w == 3 || w == 4))
        {
            const float tau = ExpMap(1.f - N(ATTACK), 0.0005f, 0.2f);
            mod_ += (m - mod_) * (1.f - std::exp(-1.f / (tau * Sr())));
            m = mod_;
        }
        const float c   = ExpMap(Clamp(cut_.Next() + m, 0.f, 1.f), 20.f, 18000.f);
        const float q   = res_.Next() * 0.95f;
        const int   pol = 1 + (p_[FLT_SLOPE] < 0 ? 0 : p_[FLT_SLOPE] > 2 ? 2 : p_[FLT_SLOPE]);
        float       x[2] = {l, r};
        for(int k = 0; k < 2; k++)
            for(int s = 0; s < pol; s++)
            {
                f_[k][s].SetFreq(c), f_[k][s].SetRes(s ? q * 0.5f : q);
                f_[k][s].Process(x[k]);
                x[k] = p_[FLT_TYPE] == 0 ? f_[k][s].Low()
                       : p_[FLT_TYPE] == 1 ? f_[k][s].Band()
                                           : f_[k][s].High();
            }
        const float lv = (Has(LEVEL) ? Level(LEVEL) : 1.f) * DbToGain(Clamp(float(p_[FLT_GAIN]), 0.f, 12.f));
        l = x[0] * lv, r = x[1] * lv;
    }
};

// 19 Equalizer: low shelf, two peaks, high shelf. Gains 0-30 = -15..+15 dB.
class Equalizer : public Effect
{
    Biquad2 b_[4];

  public:
    void Changed(int) override
    {
        using namespace fxp::fx19;
        // MID Q and MID2 Q: 0.5, 1, 2, 4, 8.
        static const float kQ[5] = {0.5f, 1.f, 2.f, 4.f, 8.f};
        b_[0].Set(Biquad::LowShelf, Sr(), Pick(kEqLowHz, p_[LOW_FREQ]), 0.7f, EqDb(LOW_GAIN));
        b_[1].Set(Biquad::Peak, Sr(), Pick(kMidHz, p_[MID_FREQ]),
                  kQ[p_[MID_Q] < 0 ? 0 : p_[MID_Q] > 4 ? 4 : p_[MID_Q]], EqDb(MID_GAIN));
        b_[2].Set(Biquad::Peak, Sr(), Pick(kMidHz, p_[MID2_FREQ]),
                  kQ[p_[MID2_Q] < 0 ? 0 : p_[MID2_Q] > 4 ? 4 : p_[MID2_Q]], Has(MID2_GAIN) ? EqDb(MID2_GAIN) : 0.f);
        b_[3].Set(Biquad::HighShelf, Sr(), Pick(kEqHighHz, p_[HIGH_FREQ]), 0.7f,
                  EqDb(HIGH_GAIN));
    }
    void Process(float &l, float &r) override
    {
        using namespace fxp::fx19;
        const float dl = l, dr = r;
        for(auto &b : b_)
            b.Process(l, r);
        const float lv = Has(LEVEL) ? Level(LEVEL) : 1.f;
        const float bl = Has(BALANCE) ? N(BALANCE) : 1.f;
        l = Mix(dl, l * lv, bl), r = Mix(dr, r * lv, bl);
    }
};

// 17 Wah: a band-pass swept by an LFO (RATE in bars, 1 - 0.01) around MANUAL.
class Wah : public Effect
{
    Svf        f_[2];
    Lfo        lfo_;
    Smooth     man_;

  public:
    void Init(const Context &c) override
    {
        Effect::Init(c);
        f_[0].Init(c.sr), f_[1].Init(c.sr);
        lfo_.Init(c.sr);
        lfo_.SetWaveform(Oscillator::WAVE_TRI);
        man_.Init(c.sr);
    }
    void Changed(int) override
    {
        using namespace fxp::fx17;
        const float bars = ScaleAt(kRateBars, p_[RATE], true);
        lfo_.SetFreq(!Has(SYNC) || p_[SYNC] ? 1.f / (bars * 4.f * ctx_->Beat()) : ExpMap(N(RATE), 0.05f, 10.f));
        man_.Set(N(MANUAL));
    }
    void Process(float &l, float &r) override
    {
        using namespace fxp::fx17;
        const float depth = Has(DEPTH) ? N(DEPTH) : 0.6f;
        const float pos   = Clamp(man_.Next() + lfo_.Process() * depth * 0.5f, 0.f, 1.f);
        const float fc    = ExpMap(pos, 250.f, 3500.f);
        float       x[2]  = {l, r};
        for(int k = 0; k < 2; k++)
        {
            const float res = 0.3f + N(PEAK) * 0.65f;
            f_[k].SetFreq(fc), f_[k].SetRes(res);
            f_[k].Process(x[k]);
            // The band output grows with the resonance: keep the level.
            x[k] = p_[FLT_TYPE] ? f_[k].Band() * (1.2f - res) : f_[k].Low();
        }
        const float bal = Has(BALANCE) ? N(BALANCE) : 1.f;
        const float lv  = Has(LEVEL) ? Level(LEVEL) : 1.f;
        l = Mix(l, x[0] * lv, bal), r = Mix(r, x[1] * lv, bal);
    }
};

// 4 Crusher: sample-rate reduction (RATE, 12 kHz down to 720 Hz as Roland
// gives it for the TR-1000's Crusher) then a low-pass (FILTER, 331 Hz -
// 15.4 kHz on the unit's own scale).
class Crusher : public Effect
{
    float   hold_[2] = {}, phase_ = 0.f;
    Biquad2 lp_;

  public:
    void Changed(int) override
    {
        using namespace fxp::fx04;
        lp_.Set(Biquad::LowPass, Sr(), ScaleAt(kCrusherHz, p_[FILTER], true), 0.7071f);
    }
    void Process(float &l, float &r) override
    {
        using namespace fxp::fx04;
        const float step = ExpMap(N(RATE), 12000.f, 720.f) / Sr();
        phase_ += step;
        if(phase_ >= 1.f)
        {
            phase_ -= 1.f;
            // 12-bit steps as the rate drops, like an old sampler.
            const float q = 2048.f;
            hold_[0]      = std::round(l * q) / q;
            hold_[1]      = std::round(r * q) / q;
        }
        float wl = hold_[0], wr = hold_[1];
        lp_.Process(wl, wr);
        l = Mix(l, wl, N(BALANCE)), r = Mix(r, wr, N(BALANCE));
    }
};

// 20 Lo-fi: nine sampler characters (rate and bits), pre/post filters, TONE
// -100..+100 as a tilt. PRE FILT 1 is plain; 2-6 add a compressor ahead of
// the converter and a darker input filter each step (Roland's description
// of the same effect on its other units). POST FILT is OFF, LPF or HPF.
class Lofi : public Effect
{
    float   hold_[2] = {}, phase_ = 0.f, env_ = 0.f;
    Biquad2 pre_, post_, tilt_lo_, tilt_hi_;

  public:
    void Changed(int) override
    {
        using namespace fxp::fx20;
        pre_.Set(Biquad::LowPass, Sr(), 18000.f / (1.f + p_[PRE_FILT] * 0.9f), 0.7071f);
        post_.Set(p_[POST_FILT] == 2 ? Biquad::HighPass : Biquad::LowPass, Sr(),
                  Has(CUTOFF) ? Pick(kMidHz, p_[CUTOFF]) : 16000.f, 0.7071f);
        const float t = (N(TONE) - 0.5f) * 2.f;
        tilt_lo_.Set(Biquad::LowShelf, Sr(), 300.f, 0.7f, -t * 9.f);
        tilt_hi_.Set(Biquad::HighShelf, Sr(), 3000.f, 0.7f, t * 9.f);
    }
    void Process(float &l, float &r) override
    {
        using namespace fxp::fx20;
        // LOFI TYPE 0-8: from mild (32 kHz, 12 bit) to crushed (6 kHz, 6 bit).
        static const float rate[9] = {32000, 26000, 22050, 18000, 15000, 12000, 10000, 8000, 6000};
        static const float bits[9] = {12, 12, 10, 10, 9, 8, 8, 7, 6};
        const int          t       = p_[LOFI_TYPE] % 9;
        float              wl = l, wr = r;
        if(p_[PRE_FILT] > 0)
        {
            pre_.Process(wl, wr);
            // 3:1 above -24 dB, 4 dB of make-up: the squashed sampler input.
            const float pk = std::fmax(std::fabs(wl), std::fabs(wr));
            env_ += (pk - env_) * (pk > env_ ? 0.01f : 0.0002f);
            const float over = env_ > 0.063f ? env_ / 0.063f : 1.f;
            const float g    = std::pow(over, -0.667f) * 1.6f;
            wl *= g, wr *= g;
        }
        phase_ += rate[t] / Sr();
        if(phase_ >= 1.f)
        {
            phase_ -= 1.f;
            const float q = std::pow(2.f, bits[t] - 1.f);
            hold_[0] = std::round(wl * q) / q, hold_[1] = std::round(wr * q) / q;
        }
        wl = hold_[0], wr = hold_[1];
        if(!Has(POST_FILT) || p_[POST_FILT] != 0)
            post_.Process(wl, wr);
        tilt_lo_.Process(wl, wr);
        tilt_hi_.Process(wl, wr);
        const float lv  = Has(LEVEL) ? Level(LEVEL) : 1.f;
        const float bal = Has(BALANCE) ? N(BALANCE) : 1.f;
        l = Mix(l, wl * lv, bal), r = Mix(r, wr * lv, bal);
    }
};

// 40 SBF, the side band filter: resonant bands at a fundamental and its
// overtones, which give unpitched sound a pitch. INTERVAL spaces the bands,
// WIDTH narrows them. TYPE picks the range INTERVAL covers: SBF1-3 low, mid,
// high with the original sound; SBF4-6 high, mid, low without it. GAIN is
// -INF, -53 .. +10 dB (0 dB at 214).
class Sbf : public Effect
{
    Delay  d_[2]{Delay(0.05f), Delay(0.05f)};
    Smooth iv_;

  public:
    void Init(const Context &c) override
    {
        Effect::Init(c);
        iv_.Init(c.sr, 30.f);
    }
    void Changed(int i) override
    {
        iv_.Set(N(fxp::fx40::INTERVAL));
        if(i < 0)
            iv_.Reset(N(fxp::fx40::INTERVAL));
    }
    void Process(float &l, float &r) override
    {
        using namespace fxp::fx40;
        static const float kLo[3] = {30.f, 100.f, 300.f}, kHi[3] = {300.f, 1000.f, 3000.f};
        const int   type  = p_[TYPE] < 0 ? 0 : p_[TYPE] > 5 ? 5 : p_[TYPE];
        const int   range = type < 3 ? type : 5 - type;
        const float f0    = ExpMap(iv_.Next(), kLo[range], kHi[range]);
        const float dly   = Sr() / f0;
        const float fb    = 0.6f + 0.385f * N(WIDTH);
        const float gain  = !Has(GAIN) ? 1.f : p_[GAIN] > 0 ? DbToGain(ScaleAt(kLevelDb, p_[GAIN], false)) : 0.f;
        float      *x[2]  = {&l, &r};
        for(int k = 0; k < 2; k++)
        {
            const float in = *x[k];
            // A feedback comb: its peaks are the bands.
            const float y  = Clamp(in + fb * d_[k].Read(dly), -4.f, 4.f);
            d_[k].Write(y);
            const float bands = (y - in) * (1.f - fb) * 2.f;
            const float wet   = (type < 3 ? in * 0.5f + bands : bands) * gain;
            *x[k] = Mix(in, wet, N(BALANCE));
        }
    }
};

std::unique_ptr<Effect> MakeFilter(int id)
{
    switch(id)
    {
        case 1: return std::make_unique<FilterDrive>();
        case 3: return std::make_unique<Isolator>();
        case 4: return std::make_unique<Crusher>();
        case 17: return std::make_unique<Wah>();
        case 19: return std::make_unique<Equalizer>();
        case 20: return std::make_unique<Lofi>();
        case 34: return std::make_unique<SuperFilter>();
        case 40: return std::make_unique<Sbf>();
        default: return nullptr;
    }
}

} // namespace sp404fx
