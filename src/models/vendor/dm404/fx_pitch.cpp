// Pitch and resonance: Resonator, Hyper-Reso, Chromatic PS, Auto Pitch,
// Harmony, Vocoder, Sub Sonic.
#include "fx_all.h"
#include "voice.h"

namespace sp404fx {

using namespace daisysp;

namespace {

float MidiHz(float note)
{
    return 440.f * std::pow(2.f, (note - 69.f) / 12.f);
}

// Chord shapes (semitones) for the resonators' CHORD.
constexpr int kChords[8][4] = {{0, 4, 7, 12}, {0, 3, 7, 12}, {0, 4, 7, 10}, {0, 3, 7, 10},
                               {0, 4, 7, 11}, {0, 5, 7, 12}, {0, 7, 12, 19}, {0, 12, 24, 0}};

// Input gain for four combs at feedback fb so that together they ring at
// about the level of what goes in: a comb's power gain is 1 / (1 - fb^2),
// four uncorrelated ones add 4x, and the damping takes some back.
float CombGain(float fb)
{
    return std::sqrt(std::fmax(1.f - fb * fb, 1e-4f)) * 0.5f * 3.2f;
}

// A tuned feedback comb with a damping filter: one resonator voice. A new
// pitch glides in over ~20 ms (the delay's read point moves smoothly), so
// turning ROOT/NOTE sweeps the ringing instead of clicking at every step.
class Comb
{
  public:
    Delay  d{0.06f};
    Biquad damp;
    float  period = 0.f, target = 100.f, glide = 0.001f, fb = 0.9f;

    void Tune(float sr, float hz)
    {
        target = Clamp(sr / hz, 2.f, 2800.f);
        glide  = 1.f - std::exp(-1.f / (0.02f * sr));
        if(period <= 0.f)
            period = target;
    }
    float Process(float x)
    {
        period += glide * (target - period);
        const float y = d.Read(period);
        d.Write(x + damp.Process(y) * fb);
        return y;
    }
};

} // namespace

// 12 Resonator: four combs on a chord built on ROOT (a MIDI note),
// FEEDBACK 0-99 %, BRIGHT opens the damping; ENV MOD lets the input's level
// raise the feedback.
class Resonator : public Effect
{
    // CHORD: the notes each shape rings, in semitones from ROOT, up to the
    // unit's six resonators. Root, Oct, UpDn, P5, then minor and major
    // shapes from the third up to the eleventh.
    struct Shape
    {
        int n;
        int semi[6];
    };
    static constexpr Shape kShapes[16] = {
        {1, {0}},
        {2, {0, 12}},
        {3, {-12, 0, 12}},
        {2, {0, 7}},
        {2, {0, 3}},
        {3, {0, 3, 7}},
        {4, {0, 3, 7, 10}},
        {5, {0, 3, 7, 10, 12}},
        {5, {0, 3, 7, 10, 14}},
        {6, {0, 3, 7, 10, 14, 17}},
        {2, {0, 4}},
        {3, {0, 4, 7}},
        {4, {0, 4, 7, 11}},
        {5, {0, 4, 7, 11, 12}},
        {5, {0, 4, 7, 11, 14}},
        {6, {0, 4, 7, 11, 14, 17}},
    };
    Comb    c_[2][6];
    Biquad2 lowcut_;
    float   env_ = 0.f, fb_ = 0.9f;
    int     n_ = 4;

    const Shape &Chord() const
    {
        const int c = p_[fxp::fx12::CHORD];
        return kShapes[c < 0 ? 0 : c > 15 ? 15 : c];
    }

  public:
    void Changed(int) override
    {
        using namespace fxp::fx12;
        const Shape &ch = Chord();
        n_ = ch.n;
        for(int k = 0; k < 2; k++)
            for(int v = 0; v < n_; v++)
            {
                c_[k][v].Tune(Sr(), MidiHz(float(p_[ROOT] + ch.semi[v]) + (k ? 0.05f : 0.f)));
                c_[k][v].damp.Set(Biquad::LowPass, Sr(), ExpMap(N(BRIGHT), 800.f, 16000.f), 0.6f);
            }
        lowcut_.Set(Biquad::HighPass, Sr(), Pick(kLowCutHz, p_[LOW_CUT_F]),
                    0.7071f);
    }
    void Process(float &l, float &r) override
    {
        using namespace fxp::fx12;
        const float a = std::fabs(l) + std::fabs(r);
        env_ += (a > env_ ? 0.01f : 0.0003f) * (a - env_);
        const float fb = Clamp(0.9f + N(FEEDBACK) * 0.098f + env_ * N(ENV_MOD) * 0.05f, 0.f, 0.998f);
        fb_ += 0.002f * (fb - fb_);
        // CombGain is for four voices; keep the ring's level with more or fewer.
        const float g = CombGain(fb_) * 2.f / std::sqrt(float(n_));
        // PANNING spreads the voices from left to right.
        const float spread = Has(PANNING) ? N(PANNING) : 1.f;
        float       wl = 0.f, wr = 0.f;
        for(int v = 0; v < n_; v++)
        {
            c_[0][v].fb = c_[1][v].fb = fb_;
            const float pos = n_ > 1 ? float(v) / float(n_ - 1) : 0.5f;
            const float pan = 0.5f + (pos - 0.5f) * spread;
            wl += c_[0][v].Process(l * g) * std::sqrt(1.f - pan) * 1.414f;
            wr += c_[1][v].Process(r * g) * std::sqrt(pan) * 1.414f;
        }
        lowcut_.Process(wl, wr);
        wl = SoftClip(wl) * 0.7f, wr = SoftClip(wr) * 0.7f; // tops out 3 dB under full scale
        // BALANCE is not among what the firmware sends: mostly wet, as the
        // unit's resonator rings over the dry sound.
        const float bal = Has(BALANCE) ? N(BALANCE) : 0.85f;
        l = Mix(l, wl, bal), r = Mix(r, wr, bal);
    }
};

// 35 Hyper-Reso: resonators on the notes of a scale around NOTE (-17..+17
// semitones from C4), SPREAD (unison ... huge) fanning them out in stereo,
// CHARACTER their brightness.
class HyperReso : public Effect
{
    Comb    c_[2][4];
    Biquad2 lowcut_;
    float   env_ = 0.f, fb_ = 0.9f;

  public:
    void Changed(int) override
    {
        using namespace fxp::fx35;
        static const int kScale[2][4] = {{0, 4, 7, 11}, {0, 3, 7, 10}};
        // raw 0-34 shows -17..-1, 1..18: semitones from the key's root, which is 1.
        const int        key  = p_[SCALE] % 12, minor = (p_[SCALE] / 12) & 1;
        const int        root = 60 + key + p_[NOTE] - 17;
        const float      sp   = float(p_[SPREAD] % 5) * 0.08f;
        for(int k = 0; k < 2; k++)
            for(int v = 0; v < 4; v++)
            {
                const float det = (k ? 1.f : -1.f) * sp * float(v + 1);
                c_[k][v].Tune(Sr(), MidiHz(float(root + kScale[minor][v] + 12 * (v & 1)) + det));
                c_[k][v].damp.Set(Biquad::LowPass, Sr(), ExpMap(N(CHARACTER), 1500.f, 18000.f), 0.6f);
            }
        lowcut_.Set(Biquad::HighPass, Sr(), p_[LOW_CUT_F] ? ExpMap(N(LOW_CUT_F), 20.f, 800.f) : 60.f,
                    0.7071f);
    }
    void Process(float &l, float &r) override
    {
        using namespace fxp::fx35;
        const float a = std::fabs(l) + std::fabs(r);
        env_ += (a > env_ ? 0.01f : 0.0003f) * (a - env_);
        const float fb = Clamp(0.9f + (Has(FEEDBACK) ? N(FEEDBACK) : 0.5f) * 0.095f
                                   + env_ * N(ENV_MOD) * 0.05f,
                               0.f, 0.998f);
        fb_ += 0.002f * (fb - fb_);
        const float g = CombGain(fb_);
        float       wl = 0.f, wr = 0.f;
        for(int v = 0; v < 4; v++)
        {
            c_[0][v].fb = c_[1][v].fb = fb_;
            wl += c_[0][v].Process(l * g);
            wr += c_[1][v].Process(r * g);
        }
        lowcut_.Process(wl, wr);
        wl = SoftClip(wl), wr = SoftClip(wr);
        const float bal = Has(BALANCE) ? N(BALANCE) : 0.85f;
        l = Mix(l, wl, bal), r = Mix(r, wr, bal);
    }
};

// 22 Chromatic PS: two pitch shifters, PITCH -24..+12 semitones (0-36),
// FINE, PAN and LEVEL each.
class ChromaticPs : public Effect
{
    PitchShifter ps_[2];
    Biquad2      lo_, hi_;

  public:
    void Init(const Context &c) override
    {
        Effect::Init(c);
        ps_[0].Init(c.sr), ps_[1].Init(c.sr);
    }
    void Changed(int) override
    {
        using namespace fxp::fx22;
        ps_[0].SetTransposition(float(p_[PITCH1] - 24) + (Has(FINE1) ? float(p_[FINE1] - 100) * 0.01f : 0.f));
        ps_[1].SetTransposition(float(p_[PITCH2] - 24) + (Has(FINE2) ? float(p_[FINE2] - 100) * 0.01f : 0.f));
        lo_.Set(Biquad::LowShelf, Sr(), 250.f, 0.7f, EqDb(EQ_LOW));
        hi_.Set(Biquad::HighShelf, Sr(), 4000.f, 0.7f, EqDb(EQ_HIGH));
    }
    void Process(float &l, float &r) override
    {
        using namespace fxp::fx22;
        const float m  = (l + r) * 0.5f;
        const float a  = ps_[0].Process(m), b = ps_[1].Process(m);
        const float la = Has(LEVEL1) ? Level(LEVEL1) : 1.f, lb = Has(LEVEL2) ? Level(LEVEL2) : 1.f;
        const float pa = Has(PAN1) ? N(PAN1) : 0.f, pb = Has(PAN2) ? N(PAN2) : 1.f;
        float       wl = a * la * std::sqrt(1.f - pa) + b * lb * std::sqrt(1.f - pb);
        float       wr = a * la * std::sqrt(pa) + b * lb * std::sqrt(pb);
        lo_.Process(wl, wr), hi_.Process(wl, wr);
        const float lv = Has(LEVEL) ? Level(LEVEL) : 1.f;
        l = Mix(l, wl * lv, N(BALANCE)), r = Mix(r, wr * lv, N(BALANCE));
    }
};

// 27 Auto Pitch and 43 Harmony (input FX), on the pitch tracker and
// formant-keeping shifter in voice.h. PITCH moves the voice an octave either
// way and FORMANT its character (- deeper, + lighter). AT PITCH pulls the
// sung note toward the nearest note of KEY (a major key, or every semitone
// on CHROMA): 0 leaves it alone, 100 snaps. ROBOT holds one note, KEY's own
// (C on CHROMA). HARMONY adds voices at the intervals Roland lists for the
// same effect on the E-4, fitted to KEY.
class Voice : public Effect
{
    VoiceAnalysis an_;
    VoiceShifter  lead_, harm_[3];
    float         corr_ = 1.f; // correction ratio, smoothed
    bool          harmony_;

    static float Bip(float n) { return (n - 0.5f) * 2.f; }

  public:
    explicit Voice(bool harmony) : harmony_(harmony) {}
    void Init(const Context &c) override
    {
        Effect::Init(c);
        an_.Init(c.sr), lead_.Init(c.sr);
        for(auto &h : harm_)
            h.Init(c.sr);
    }
    void Process(float &l, float &r) override
    {
        using namespace fxp::fx43; // PITCH, FORMANT, BALANCE, AT_PITCH, KEY as fx27
        const float in = (l + r) * 0.5f;
        an_.Write(in);
        const float shift   = std::exp2(Bip(N(PITCH)));
        const float formant = std::exp2(Bip(N(FORMANT)) * 0.75f);
        const float at      = N(AT_PITCH);
        const int   key     = p_[KEY] < 0 ? 0 : p_[KEY] > 12 ? 0 : p_[KEY];
        const float hz      = an_.Hz();
        // Pitch correction: part of the way to the nearest allowed note, and
        // quicker the higher AT PITCH is, which is the hard-tuned warble.
        float want = 1.f;
        if(hz > 0.f && at > 0.f)
            want = std::pow(SnapHz(hz, key) / hz, at);
        corr_ += (want - corr_) * (0.0005f + 0.02f * at * at);
        const bool robot = !harmony_ && p_[fxp::fx27::ROBOT] != 0;
        float      wet;
        if(robot)
        {
            // KEY's root between A2 and Ab3 (CHROMA: C3), moved by PITCH.
            const int   semi = key ? key - 1 : 3;
            const float note = 110.f * std::exp2(float(semi) / 12.f);
            wet = lead_.ProcessAtHz(an_, note * shift, formant);
        }
        else
            wet = lead_.Process(an_, corr_ * shift, formant);
        float wl = wet, wr = wet;
        if(harmony_)
        {
            static const int   kIv[10][3] = {{0, 0, 0},  {7, 0, 0},  {12, 0, 0},  {12, -12, 0}, {12, -12, 7},
                                             {4, 0, 0},  {4, 7, 0},  {4, -5, 0},  {4, 7, 11},   {4, 7, -1}};
            static const float kPan[3]    = {0.25f, 0.75f, 0.5f};
            const int          h          = p_[HARMONY] < 0 ? 0 : p_[HARMONY] > 9 ? 9 : p_[HARMONY];
            const float        base       = hz * corr_ * shift;
            // Three added voices are no louder together than one.
            const float        each       = 0.7f / std::sqrt(float((kIv[h][0] != 0) + (kIv[h][1] != 0) + (kIv[h][2] != 0)) + 1e-9f);
            for(int v = 0; v < 3; v++)
            {
                const int iv = kIv[h][v];
                if(!iv)
                    continue;
                float y;
                if(hz > 0.f && key && iv % 12)
                    // In a key the interval takes the scale's own size: a
                    // third is major or minor as the note under it asks.
                    y = harm_[v].ProcessAtHz(an_, SnapHz(base * std::exp2((float(iv) - 0.2f) / 12.f), key), formant);
                else
                    y = harm_[v].Process(an_, corr_ * shift * std::exp2(float(iv) / 12.f), formant);
                wl += y * each * (1.f - kPan[v]) * 2.f, wr += y * each * kPan[v] * 2.f;
            }
        }
        const float bal = N(BALANCE);
        l = Mix(l, wl, bal), r = Mix(r, wr, bal);
    }
};

// 42 Vocoder (input FX): the input's spectrum shapes saws; 12 bands. NOTE
// is a step of SCALE (1 its root, in the octave of C3), CHORD stacks more
// steps of the scale on it, FORMANT slides the bands the saws are heard
// through, TONE tilts the result.
class Vocoder : public Effect
{
    static constexpr int kBands = 12;
    Biquad               mod_[kBands], car_[kBands];
    float                env_[kBands] = {};
    Oscillator           saw_[4];
    Biquad2              lo_, hi_;
    int                  voices_ = 1;

    // Semitones of scale step `d` (0 the root, negative below it).
    static int Step(int d, bool minor)
    {
        static const int kMaj[7] = {0, 2, 4, 5, 7, 9, 11}, kMin[7] = {0, 2, 3, 5, 7, 8, 10};
        const int        oct = d >= 0 ? d / 7 : -((6 - d) / 7), deg = d - oct * 7;
        return oct * 12 + (minor ? kMin[deg] : kMaj[deg]);
    }

  public:
    void Init(const Context &c) override
    {
        Effect::Init(c);
        for(auto &s : saw_)
            s.Init(c.sr), s.SetWaveform(Oscillator::WAVE_POLYBLEP_SAW), s.SetAmp(0.3f);
    }
    void Changed(int) override
    {
        using namespace fxp::fx42;
        const float slide = std::exp2((N(FORMANT) - 0.5f) * 1.5f);
        for(int b = 0; b < kBands; b++)
        {
            const float f = ExpMap(b / float(kBands - 1), 120.f, 7000.f);
            mod_[b].Set(Biquad::BandPass, Sr(), f, 5.f);
            car_[b].Set(Biquad::BandPass, Sr(), Clamp(f * slide, 60.f, 0.45f * Sr()), 5.f);
        }
        // CHORD in scale steps above (or below) NOTE.
        static const int kSteps[10][4] = {{0, 0, 0, 0},  {0, 4, 0, 0},  {0, 7, 0, 0},  {0, 7, -7, 0}, {0, 7, -7, 4},
                                          {0, 2, 0, 0},  {0, 2, 4, 0},  {0, 2, -3, 0}, {0, 2, 4, 6},  {0, 2, 4, -1}};
        static const int kCount[10]    = {1, 2, 2, 3, 4, 2, 3, 3, 4, 4};
        const int        ch            = p_[CHORD] < 0 ? 0 : p_[CHORD] > 9 ? 9 : p_[CHORD];
        const int        sc            = p_[SCALE] < 0 ? 0 : p_[SCALE] > 23 ? 23 : p_[SCALE];
        const int        note          = (p_[NOTE] < 0 ? 0 : p_[NOTE] > 34 ? 34 : p_[NOTE]) - 17;
        voices_                        = kCount[ch];
        for(int v = 0; v < 4; v++)
            saw_[v].SetFreq(MidiHz(float(48 + sc % 12 + Step(note + kSteps[ch][v], sc >= 12))));
        const float t = (N(TONE) - 0.5f) * 2.f;
        lo_.Set(Biquad::LowShelf, Sr(), 300.f, 0.7f, -t * 9.f);
        hi_.Set(Biquad::HighShelf, Sr(), 3000.f, 0.7f, t * 9.f);
    }
    void Process(float &l, float &r) override
    {
        using namespace fxp::fx42;
        const float in  = (l + r) * 0.5f;
        float       car = 0.f;
        for(int v = 0; v < voices_; v++)
            car += saw_[v].Process();
        car *= 1.7f / std::sqrt(float(voices_) + 2.f);
        float out = 0.f;
        for(int b = 0; b < kBands; b++)
        {
            const float m = std::fabs(mod_[b].Process(in));
            env_[b] += (m > env_[b] ? 0.02f : 0.002f) * (m - env_[b]);
            out += car_[b].Process(car) * env_[b] * 9.f;
        }
        float wl = out, wr = out;
        lo_.Process(wl, wr), hi_.Process(wl, wr);
        const float lv = Has(LEVEL) ? Level(LEVEL) : 1.f, bal = Has(BALANCE) ? N(BALANCE) : 1.f;
        l = Mix(l, wl * lv, bal), r = Mix(r, wr * lv, bal);
    }
};

// 45 Sub Sonic: adds an octave below, filtered to the lows.
class SubSonic : public Effect
{
    PitchShifter ps_;
    Biquad       lp_;

  public:
    void Init(const Context &c) override
    {
        Effect::Init(c);
        ps_.Init(c.sr);
        ps_.SetTransposition(-12.f);
        lp_.Set(Biquad::LowPass, c.sr, 150.f, 0.7071f);
    }
    void Process(float &l, float &r) override
    {
        const float s = lp_.Process(ps_.Process((l + r) * 0.5f)) * 2.f * N(fxp::fx45::BALANCE);
        l += s, r += s;
    }
};

std::unique_ptr<Effect> MakePitch(int id)
{
    switch(id)
    {
        case 12: return std::make_unique<Resonator>();
        case 22: return std::make_unique<ChromaticPs>();
        case 27: return std::make_unique<Voice>(false);
        case 35: return std::make_unique<HyperReso>();
        case 42: return std::make_unique<Vocoder>();
        case 43: return std::make_unique<Voice>(true);
        case 45: return std::make_unique<SubSonic>();
        default: return nullptr;
    }
}

std::unique_ptr<Effect> MakeEffect(int id)
{
    for(auto make : {MakeFilter, MakeMod, MakeDelay, MakeReverb, MakeDrive, MakePitch})
        if(auto fx = make(id))
            return fx;
    return nullptr;
}

} // namespace sp404fx
