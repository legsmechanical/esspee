// Monophonic voice pitch tracking and formant-preserving pitch shifting
// (TD-PSOLA), for Auto Pitch, Harmony and the Vocoder's pitch input.
// Header-only, C++17, standard library only. Original code, MIT licensed.
//
// API (namespace sp404fx):
//
//   class VoiceAnalysis {                 // one per input; shared by voices
//     void  Init(float sample_rate);      // the only place memory is allocated
//     void  Reset();                      // clear state, keep allocations
//     void  Write(float in);              // once per sample, before voices
//     float Hz() const;                   // smoothed f0, 0 when unvoiced
//     float Period() const;               // samples; when unvoiced the
//                                         // fixed 6 ms grain period (never 0)
//     bool  Voiced() const;
//     float Confidence() const;           // 0..1 periodicity of last frame
//     float SampleRate() const;
//   };
//   class VoiceShifter {                  // one per output voice
//     void  Init(float sample_rate);
//     void  Reset();
//     float Process(const VoiceAnalysis &a, float pitch_ratio, float formant_ratio);
//     float ProcessAtHz(const VoiceAnalysis &a, float target_hz, float formant_ratio);
//     int   LatencySamples() const;       // nominal delay of the output
//     static constexpr float kLatencySeconds = 0.020f;
//   };
//   float SnapHz(float hz, int key);      // key 0 chromatic, 1..12 = major
//                                         // of A Bb B C Db D Eb E F Gb G Ab
//
// pitch_ratio 0.25..4 (output f0 / input f0), formant_ratio 0.5..2 (1 keeps
// the formants wherever the pitch goes), target_hz 20..2000. Values outside
// are clamped, NaN falls back to 1 (or 100 Hz).
//
// Call order per sample: analysis.Write(x); then each voice's Process().
// A voice must be called every sample once started (it keeps its own grain
// clock against the analysis' sample counter). The output is delayed by
// about LatencySamples() (20 ms) relative to the input; mix the dry signal
// through a matching delay if the two must line up. For voices under
// ~100 Hz, or formant_ratio < 1, the effective delay grows by up to one
// period because grains are taken from the newest complete pitch mark.
//
// How it works
//  - Analysis: DC blocker, 4th-order low-pass at 2.2 kHz, decimation to
//    ~12 kHz, and every 5 ms a YIN cumulative-mean-normalised difference
//    over a 17 ms window (lags 60..1000 Hz), absolute threshold + parabolic
//    interpolation, a sub-octave check, median-of-3 and log-domain
//    smoothing; voicing with hysteresis and a 10 ms hangover. The coarse lag
//    is refined at the full rate (8 lags around it) for accuracy.
//  - Pitch marks: while voiced, one per cycle. A band-pass tuned to f0
//    gives a clean maximum per cycle (searched +-30 % around one period
//    after the last), and the mark sits at a smoothed offset from it onto
//    the cycle's energy peak (the glottal pulse), so grains are centred on
//    the pulse and evenly spaced. While unvoiced, marks free-run every 6 ms.
//  - Synthesis (voiced): every output period a Hann grain of two input
//    periods (capped at 4x overlap) is taken around the mark nearest to
//    "now - latency", read at formant_ratio speed (cubic interpolation) and
//    overlap-added, scaled by 1/sqrt(mean overlap).
//  - Synthesis (unvoiced): Hann grains of 12 ms / formant_ratio taken at
//    exactly "now - latency" with 50 % overlap: a constant-sum overlap-add,
//    so consonants, noise, drums and DC pass at their level, unshifted but
//    formant-scaled.
//  - Level: a slow gain (60 ms energies, 0.3..3) matches the output's
//    loudness to the input's, since a formant-preserving shift legitimately
//    changes it by up to ~8 dB on high voices; a peak guard keeps the output
//    under 1.4x the input's recent peak.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace sp404fx {

namespace voice_detail {

constexpr float kPi = 3.14159265358979f;

// Clamp that maps NaN to `nan_value`.
inline float Lim(float x, float lo, float hi, float nan_value)
{
    if(!(x == x))
        return nan_value;
    return x < lo ? lo : (x > hi ? hi : x);
}

// Transposed direct form II biquad with denormal flushing.
struct Biquad
{
    float b0 = 1.f, b1 = 0.f, b2 = 0.f, a1 = 0.f, a2 = 0.f, z1 = 0.f, z2 = 0.f;

    void Clear() { z1 = z2 = 0.f; }
    float Process(float x)
    {
        const float y = b0 * x + z1;
        z1            = b1 * x - a1 * y + z2;
        z2            = b2 * x - a2 * y;
        if(!(std::fabs(z1) > 1e-20f)) // also catches NaN
            z1 = 0.f;
        if(!(std::fabs(z2) > 1e-20f))
            z2 = 0.f;
        return y;
    }
    // RBJ cookbook designs.
    void LowPass(float sr, float hz, float q)
    {
        const float w = 2.f * kPi * hz / sr, c = std::cos(w), al = std::sin(w) / (2.f * q);
        const float n = 1.f / (1.f + al);
        b0 = b2 = 0.5f * (1.f - c) * n;
        b1      = (1.f - c) * n;
        a1      = -2.f * c * n;
        a2      = (1.f - al) * n;
    }
    void BandPass(float sr, float hz, float q) // 0 dB peak gain
    {
        const float w = 2.f * kPi * hz / sr, c = std::cos(w), al = std::sin(w) / (2.f * q);
        const float n = 1.f / (1.f + al);
        b0            = al * n;
        b1            = 0.f;
        b2            = -al * n;
        a1            = -2.f * c * n;
        a2            = (1.f - al) * n;
    }
};

inline int NextPow2(int n)
{
    int p = 1;
    while(p < n)
        p <<= 1;
    return p;
}

} // namespace voice_detail

class VoiceShifter;

class VoiceAnalysis
{
  public:
    void Init(float sample_rate)
    {
        sr_ = voice_detail::Lim(sample_rate, 8000.f, 192000.f, 48000.f);
        dec_ = std::max(1, int(std::lround(sr_ / 12000.f)));
        const float fd = sr_ / float(dec_);
        tau_min_       = std::max(2, int(fd / 1000.f) - 1);
        tau_max_       = std::min(kTau - 1, int(std::ceil(fd / 60.f)) + 2);
        win_           = tau_max_;
        hop_           = std::max(1, int(std::lround(fd * 0.005f)));
        p_fix_         = std::max(16, int(std::lround(sr_ * 0.006f)));
        p_min_         = sr_ / 1000.f;
        p_max_         = sr_ / 60.f;

        const int n = voice_detail::NextPow2(int(sr_ * 0.25f));
        buf_.assign(size_t(n), 0.f);
        bp_.assign(size_t(n), 0.f);
        env_.assign(size_t(n), 0.f);
        mask_ = n - 1;
        const int dn = voice_detail::NextPow2(win_ + tau_max_ + 8);
        dbuf_.assign(size_t(dn), 0.f);
        dmask_ = dn - 1;
        x_.assign(size_t(win_ + kTau + 8), 0.f);
        d_.assign(size_t(kTau + 2), 0.f);
        dn_.assign(size_t(tau_max_ + 2), 0.f);
        fx_.assign(size_t(kRefineWin + int(p_max_) + 32), 0.f);
        lp1_.LowPass(sr_, 2200.f, 0.5412f);
        lp2_.LowPass(sr_, 2200.f, 1.3066f);
        dc_r_ = std::exp(-2.f * voice_detail::kPi * 30.f / sr_);
        env_k_ = 1.f - std::exp(-1.f / (0.0003f * sr_));
        Reset();
    }

    void Reset()
    {
        std::fill(buf_.begin(), buf_.end(), 0.f);
        std::fill(bp_.begin(), bp_.end(), 0.f);
        std::fill(env_.begin(), env_.end(), 0.f);
        env_y_ = 0.f;
        cx_ = 1.f;
        sy_ = 0.f;
        last_bp_ = -1;
        std::fill(dbuf_.begin(), dbuf_.end(), 0.f);
        lp1_.Clear();
        lp2_.Clear();
        bpf_.Clear();
        bpf_.BandPass(sr_, 150.f, 0.8f);
        dc_x1_ = dc_y1_ = 0.f;
        w_ = dw_ = 0;
        dphase_ = hopc_ = 0;
        voiced_         = false;
        hang_           = 0;
        period_         = float(p_fix_);
        hz_             = 0.f;
        conf_           = 0.f;
        pending_                       = 0.f;
        nmarks_                        = 0;
        pred_                          = 0;
    }

    void Write(float in)
    {
        in = voice_detail::Lim(in, -8.f, 8.f, 0.f);
        buf_[size_t(w_ & mask_)] = in;
        // DC blocker.
        float hp = in - dc_x1_ + dc_r_ * dc_y1_;
        if(!(std::fabs(hp) > 1e-20f))
            hp = 0.f;
        dc_x1_ = in;
        dc_y1_ = hp;
        bp_[size_t(w_ & mask_)] = bpf_.Process(hp);
        const float lp           = lp2_.Process(lp1_.Process(hp));
        env_y_ += env_k_ * (lp * lp - env_y_);
        if(!(env_y_ > 1e-20f))
            env_y_ = 0.f;
        env_[size_t(w_ & mask_)] = env_y_;
        if(++dphase_ >= dec_)
        {
            dphase_ = 0;
            dbuf_[size_t(dw_ & dmask_)] = lp;
            ++dw_;
            if(++hopc_ >= hop_)
            {
                hopc_ = 0;
                Analyze();
            }
        }
        ++w_;
        PlaceMarks();
    }

    float Hz() const { return voiced_ ? hz_ : 0.f; }
    float Period() const { return voiced_ ? period_ : float(p_fix_); }
    bool  Voiced() const { return voiced_; }
    float Confidence() const { return conf_; }
    float SampleRate() const { return sr_; }

  private:
    friend class VoiceShifter;

    struct Mark
    {
        int64_t pos    = 0;
        float   period = 0.f;
        bool    voiced = false;
    };
    static constexpr int kMarks     = 128; // power of two
    static constexpr int kRefineWin = 1024;
    static constexpr int kTau       = 224; // lag-loop length (>= fd/60 + 3)

    float Sample(int64_t i) const { return buf_[size_t(i & mask_)]; }
    int64_t Count() const { return w_; }
    int64_t Oldest() const { return w_ - int64_t(mask_) + 1; }

    // Nearest mark to `target` among marks at or before `maxpos`.
    const Mark *Nearest(double target, int64_t maxpos) const
    {
        const Mark *best = nullptr;
        double      bd   = 1e300;
        const int   cnt  = int(std::min<int64_t>(nmarks_, kMarks));
        for(int i = 0; i < cnt; ++i)
        {
            const Mark &m = marks_[size_t((nmarks_ - 1 - i) & (kMarks - 1))];
            if(m.pos > maxpos)
                continue;
            const double dd = std::fabs(double(m.pos) - target);
            if(dd < bd)
            {
                bd   = dd;
                best = &m;
            }
            else if(double(m.pos) < target)
                break;
        }
        return best;
    }

    void PushMark(int64_t pos, float period, bool voiced)
    {
        Mark &m  = marks_[size_t(nmarks_ & (kMarks - 1))];
        m.pos    = pos;
        m.period = period;
        m.voiced = voiced;
        ++nmarks_;
    }

    // Pitch marks. While voiced, the band-pass (tuned to f0) gives one clean
    // maximum per cycle, found within +-30 % of a period from where the last
    // one predicts it; that keeps every mark at the same phase of the cycle.
    // The mark itself is then moved onto the cycle's energy peak (the
    // glottal pulse), using a smoothed circular average of where that peak
    // sits relative to the band-pass maximum: grains centred on the pulse
    // carry a smooth spectrum (cleaner formants at high pitch), and the
    // average keeps marks evenly spaced. Unvoiced marks free-run every 6 ms.
    void PlaceMarks()
    {
        const int64_t newest = w_ - 1;
        if(pred_ < newest - int64_t(4.f * p_max_))
            pred_ = newest; // resync after anything odd
        if(!voiced_)
        {
            if(nmarks_ > 0)
                pred_ = std::max(pred_, marks_[size_t((nmarks_ - 1) & (kMarks - 1))].pos + 1);
            if(newest >= pred_ + 4)
            {
                PushMark(pred_, float(p_fix_), false);
                pred_ += p_fix_;
            }
            return;
        }
        const float P = period_;
        const int   R = std::max(2, int(0.3f * P));
        if(newest < pred_ + R + 1)
            return;
        int64_t       lo = pred_ - R;
        const int64_t hi = pred_ + R;
        if(last_bp_ >= 0)
            lo = std::max(lo, last_bp_ + int64_t(0.6f * P));
        lo = std::max(lo, Oldest());
        if(lo > hi)
            lo = hi;
        int64_t bpm = lo;
        float   bv  = bp_[size_t(lo & mask_)];
        for(int64_t i = lo + 1; i <= hi; ++i)
        {
            const float v = bp_[size_t(i & mask_)];
            if(v > bv)
            {
                bv  = v;
                bpm = i;
            }
        }
        last_bp_ = bpm;
        pred_    = bpm + int64_t(std::lround(P));

        // Energy peak within the cycle that ends at the band-pass maximum.
        const int64_t elo = std::max(bpm - int64_t(P) + 1, Oldest());
        int64_t       ep  = bpm;
        float         ev  = -1.f;
        for(int64_t i = elo; i <= bpm; ++i)
        {
            const float v = env_[size_t(i & mask_)];
            if(v > ev)
            {
                ev = v;
                ep = i;
            }
        }
        const float th = 2.f * voice_detail::kPi * float(ep - bpm) / P;
        const Mark *last = nmarks_ > 0 ? &marks_[size_t((nmarks_ - 1) & (kMarks - 1))] : nullptr;
        const bool  cont = last != nullptr && last->voiced;
        if(cont)
        {
            cx_ = 0.75f * cx_ + 0.25f * std::cos(th);
            sy_ = 0.75f * sy_ + 0.25f * std::sin(th);
        }
        else
        {
            cx_ = std::cos(th);
            sy_ = std::sin(th);
        }
        const float  off = std::atan2(sy_, cx_) / (2.f * voice_detail::kPi) * P;
        const double a0  = double(bpm) + double(off);
        // Of the candidates one period apart, take the one that continues
        // the mark sequence best and whose data is complete.
        double pos = -1.0, bd = 1e300;
        for(int k = -1; k <= 1; ++k)
        {
            const double c = a0 + double(k) * double(P);
            if(c > double(newest - 4) || c < double(Oldest()))
                continue;
            const double dd = cont ? std::fabs(c - double(last->pos) - double(P)) : -c;
            if(dd < bd)
            {
                bd  = dd;
                pos = c;
            }
        }
        if(pos < 0.0)
            return;
        const int64_t ip = int64_t(std::llround(pos));
        if(cont && double(ip - last->pos) < 0.5 * double(P))
            return;
        PushMark(ip, P, true);
    }

    void Analyze()
    {
        const int N = win_ + tau_max_;
        if(dw_ < N)
            return;
        float *x = x_.data();
        const int64_t s = dw_ - N;
        float e = 0.f;
        for(int i = 0; i < N; ++i)
        {
            const float v = dbuf_[size_t((s + i) & dmask_)];
            x[i]          = v;
            e += v * v;
        }
        const float rms = std::sqrt(e / float(N));

        // Difference function, lag loop innermost (vectorises without
        // reassociating floats).
        // A fixed lag count and restrict pointers let GCC vectorise this
        // at -O2 too; lags past tau_max_ are computed and ignored.
        float *d = d_.data();
        d[0]     = 0.f;
        DiffAccum(d + 1, x, win_);
        // Cumulative mean normalised difference.
        float *dn  = dn_.data();
        dn[0]      = 1.f;
        double run = 0.0;
        for(int t = 1; t <= tau_max_; ++t)
        {
            run += double(d[t]);
            dn[t] = run > 1e-12 ? float(double(d[t]) * double(t) / run) : 1.f;
        }

        constexpr float kThresh = 0.15f;
        int             tau     = -1;
        for(int t = tau_min_; t < tau_max_; ++t)
        {
            if(dn[t] < kThresh)
            {
                while(t + 1 < tau_max_ && dn[t + 1] < dn[t])
                    ++t;
                tau = t;
                break;
            }
        }
        if(tau < 0)
        {
            tau = tau_min_;
            for(int t = tau_min_ + 1; t < tau_max_; ++t)
                if(dn[t] < dn[tau])
                    tau = t;
        }
        // Sub-octave check: a harmonic-heavy voice can dip below the
        // threshold at half its period; prefer the double lag when it is
        // clearly more periodic (minima compared after interpolation, since
        // integer lags sample a short period's dip coarsely).
        if(2 * tau + 1 < tau_max_)
        {
            int t2 = 2 * tau;
            if(dn[t2 - 1] < dn[t2])
                --t2;
            if(dn[t2 + 1] < dn[t2])
                ++t2;
            const float m1 = DipMin(dn, tau), m2 = DipMin(dn, t2);
            const float prev_dec = period_ / float(dec_);
            const bool  near_prev =
                voiced_ && std::fabs(prev_dec - float(t2)) < 0.12f * float(t2);
            if(m1 > 0.05f && m2 < 0.5f * m1 && (near_prev || m2 < 0.25f * m1))
                tau = t2;
        }
        const float best = dn[tau];
        conf_            = voice_detail::Lim(1.f - best, 0.f, 1.f, 0.f);

        float shift = 0.f;
        if(tau > 1 && tau < tau_max_)
        {
            const float a = d[tau - 1], b = d[tau], c = d[tau + 1];
            const float den = a - 2.f * b + c;
            if(den > 1e-12f)
                shift = voice_detail::Lim(0.5f * (a - c) / den, -0.5f, 0.5f, 0.f);
        }
        float per = (float(tau) + shift) * float(dec_);

        const bool loud = rms > 1e-3f;
        const bool periodic = best < (voiced_ ? 0.35f : 0.2f);
        if(loud && periodic)
        {
            per = Refine(per, (float(win_) + float(tau)) * 0.5f * float(dec_));
            per = voice_detail::Lim(per, p_min_, p_max_, float(p_fix_));
            if(!voiced_)
            {
                period_  = per;
                pending_ = 0.f;
            }
            else
            {
                // Small moves (vibrato, glides) follow with light smoothing;
                // a jump over a semitone must be seen twice in a row, which
                // rejects single-frame octave errors.
                const float lr = std::log2(per / period_);
                if(std::fabs(lr) <= 1.f / 12.f)
                {
                    period_ *= std::exp2(0.6f * lr);
                    pending_ = 0.f;
                }
                else if(pending_ > 0.f && std::fabs(std::log2(per / pending_)) <= 1.f / 12.f)
                {
                    period_  = per;
                    pending_ = 0.f;
                }
                else
                    pending_ = per;
            }
            voiced_ = true;
            hang_   = 2;
            hz_     = sr_ / period_;
            const float bphz = voice_detail::Lim(hz_, 40.f, 0.45f * sr_, 150.f);
            bpf_.BandPass(sr_, bphz, 0.8f);
        }
        else if(voiced_ && --hang_ <= 0)
        {
            voiced_ = false;
        }
    }

    // d[t-1] = sum over j < win of (x[j] - x[j + t])^2, t = 1..kTau.
    static void DiffAccum(float *__restrict d, const float *__restrict x, int win)
    {
        for(int t = 0; t < kTau; ++t)
            d[t] = 0.f;
        for(int j = 0; j < win; ++j)
        {
            const float  xj = x[j];
            const float *xt = x + j + 1;
            for(int t = 0; t < kTau; ++t)
            {
                const float df = xj - xt[t];
                d[t] += df * df;
            }
        }
    }

    // Parabola-interpolated value of a dip of dn at integer lag t.
    static float DipMin(const float *dn, int t)
    {
        const float a = dn[t - 1], b = dn[t], c = dn[t + 1];
        const float den = a - 2.f * b + c;
        if(!(den > 1e-9f))
            return b;
        const float sh = voice_detail::Lim(0.5f * (a - c) / den, -0.5f, 0.5f, 0.f);
        return std::max(0.f, b - 0.25f * (a - c) * sh);
    }

    // Refine a period (full-rate samples) against the raw input: the
    // difference function at 8 integer lags around it, parabolic minimum.
    float Refine(float per, float center_back)
    {
        const int t0 = int(std::floor(per)) - 3;
        if(t0 < 2)
            return per;
        const int W   = std::min(kRefineWin, std::max(256, int(1.5f * per) + 128));
        const int len = W + t0 + 8;
        // Same stretch of input the coarse estimate looked at.
        const int64_t s = w_ - int64_t(center_back) - len / 2;
        if(s < std::max<int64_t>(0, Oldest()) || len > int(fx_.size()))
            return per;
        float *x = fx_.data();
        for(int i = 0; i < len; ++i)
            x[i] = buf_[size_t((s + i) & mask_)];
        float acc[8] = {0, 0, 0, 0, 0, 0, 0, 0};
        for(int j = 0; j < W; ++j)
        {
            const float  xj = x[j];
            const float *xt = x + j + t0;
            for(int k = 0; k < 8; ++k)
            {
                const float df = xj - xt[k];
                acc[k] += df * df;
            }
        }
        int k = 1;
        for(int i = 2; i < 7; ++i)
            if(acc[i] < acc[k])
                k = i;
        const float a = acc[k - 1], b = acc[k], c = acc[k + 1];
        const float den = a - 2.f * b + c;
        float       sh  = 0.f;
        if(den > 1e-20f)
            sh = voice_detail::Lim(0.5f * (a - c) / den, -0.5f, 0.5f, 0.f);
        const float r = float(t0 + k) + sh;
        // Trust it only near the coarse value.
        return std::fabs(r - per) < 2.5f ? r : per;
    }

    float sr_ = 48000.f;
    int   dec_ = 4, tau_min_ = 11, tau_max_ = 202, win_ = 202, hop_ = 60, p_fix_ = 288;
    float p_min_ = 48.f, p_max_ = 800.f;

    std::vector<float> buf_, bp_, env_, dbuf_, x_, d_, dn_, fx_;
    float              env_y_ = 0.f, env_k_ = 0.1f, cx_ = 1.f, sy_ = 0.f;
    int64_t            last_bp_ = -1;
    int64_t mask_ = 0, dmask_ = 0;
    int64_t w_ = 0, dw_ = 0;
    int     dphase_ = 0, hopc_ = 0;

    voice_detail::Biquad lp1_, lp2_, bpf_;
    float                dc_r_ = 0.996f, dc_x1_ = 0.f, dc_y1_ = 0.f;

    bool  voiced_ = false;
    int   hang_   = 0;
    float period_ = 288.f, hz_ = 0.f, conf_ = 0.f;
    float pending_ = 0.f;

    Mark    marks_[kMarks];
    int64_t nmarks_ = 0;
    int64_t pred_   = 0;
};

class VoiceShifter
{
  public:
    static constexpr float kLatencySeconds = 0.020f;

    void Init(float sample_rate)
    {
        sr_  = voice_detail::Lim(sample_rate, 8000.f, 192000.f, 48000.f);
        lat_ = int(std::lround(sr_ * kLatencySeconds));
        ke_  = 1.f - std::exp(-1.f / (0.06f * sr_));
        kup_ = 1.f - std::exp(-float(kAgcBlock) / (0.08f * sr_));
        kdn_ = 1.f - std::exp(-float(kAgcBlock) / (0.01f * sr_));
        pk_rel_ = std::exp(-1.f / (0.3f * sr_));
        lg_rel_ = 1.f - std::exp(-1.f / (0.05f * sr_));
        Reset();
    }
    void Reset()
    {
        for(Grain &g : grains_)
            g.active = false;
        started_ = false;
        next_    = 0.0;
        ein_ = eout_ = 0.f;
        agc_         = 1.f;
        agc_cnt_     = 0;
        pk_          = 0.f;
        lg_          = 1.f;
    }
    int LatencySamples() const { return lat_; }

    float Process(const VoiceAnalysis &a, float pitch_ratio, float formant_ratio)
    {
        return Run(a, voice_detail::Lim(pitch_ratio, 0.25f, 4.f, 1.f), 0.f,
                   voice_detail::Lim(formant_ratio, 0.5f, 2.f, 1.f));
    }
    float ProcessAtHz(const VoiceAnalysis &a, float target_hz, float formant_ratio)
    {
        return Run(a, 1.f, voice_detail::Lim(target_hz, 20.f, 2000.f, 100.f),
                   voice_detail::Lim(formant_ratio, 0.5f, 2.f, 1.f));
    }

  private:
    static constexpr int kGrains   = 16;
    static constexpr int kAgcBlock = 32;
    struct Grain
    {
        bool    active = false;
        int64_t ipos   = 0;   // integer read position (input index)
        float   frac   = 0.f; // fractional part, 0..1
        float   step   = 1.f; // input samples per output sample
        int     k = 0, len = 0;
        float   c = 1.f, s = 0.f, cd = 1.f, sd = 0.f; // window phasor
        float   gain = 1.f;
    };

    float Run(const VoiceAnalysis &a, float ratio, float hz, float fr)
    {
        const int64_t n = a.Count() - 1;
        if(n < 8 || a.buf_.empty())
            return 0.f;
        if(!started_ || next_ < double(n) - 4.0 * double(a.p_max_) ||
           next_ > double(n) + 4.0 * double(a.p_max_))
        {
            started_ = true;
            next_    = double(n);
        }
        while(double(n) >= next_)
            Spawn(a, n, ratio, hz, fr);

        float y = 0.f;
        for(Grain &g : grains_)
        {
            if(!g.active)
                continue;
            const float w = 0.5f - 0.5f * g.c;
            // Catmull-Rom cubic at ipos + frac.
            const float xm = a.Sample(g.ipos - 1), x0 = a.Sample(g.ipos);
            const float x1 = a.Sample(g.ipos + 1), x2 = a.Sample(g.ipos + 2);
            const float t  = g.frac;
            const float c1 = 0.5f * (x1 - xm);
            const float c2 = xm - 2.5f * x0 + 2.f * x1 - 0.5f * x2;
            const float c3 = 0.5f * (x2 - xm) + 1.5f * (x0 - x1);
            const float v  = ((c3 * t + c2) * t + c1) * t + x0;
            y += g.gain * w * v;
            // Advance.
            const float nc = g.c * g.cd - g.s * g.sd;
            g.s            = g.s * g.cd + g.c * g.sd;
            g.c            = nc;
            g.frac += g.step;
            const int adv = int(g.frac);
            g.ipos += adv;
            g.frac -= float(adv);
            if(++g.k >= g.len)
                g.active = false;
        }
        if(!(std::fabs(y) < 8.f))
            y = (y == y) ? (y > 0.f ? 8.f : -8.f) : 0.f;

        // Level match: formant-preserving resynthesis samples the input's
        // spectral envelope at new harmonic positions, so its loudness
        // varies with the ratio (by up to ~10 dB on high voices). A slow
        // gain (60 ms energies, 80 ms up / 10 ms down, 0.3..3) holds the
        // output at the input's level; silence leaves it alone.
        const float xin = a.Sample(n - lat_);
        ein_ += ke_ * (xin * xin - ein_);
        eout_ += ke_ * (y * y - eout_);
        if(!(ein_ > 1e-30f))
            ein_ = 0.f;
        if(!(eout_ > 1e-30f))
            eout_ = 0.f;
        if(++agc_cnt_ >= kAgcBlock)
        {
            agc_cnt_ = 0;
            if(ein_ > 1e-9f || eout_ > 1e-9f)
            {
                const float t = voice_detail::Lim(std::sqrt((ein_ + 1e-10f) / (eout_ + 1e-10f)), 0.3f, 3.f, 1.f);
                agc_ += (t < agc_ ? kdn_ : kup_) * (t - agc_);
            }
        }
        // Peak guard: never more than 1.4x the input's recent peak (300 ms
        // release), with an instant gain cut that recovers over 50 ms. Only
        // extreme cases reach it (sparse grains of a far-down shift).
        const float ax = std::fabs(xin);
        pk_            = ax > pk_ ? ax : pk_ * pk_rel_;
        if(!(pk_ > 1e-20f))
            pk_ = 0.f;
        y *= agc_;
        const float lim = 1.4f * pk_ + 1e-6f, ay = std::fabs(y) * lg_;
        if(ay > lim)
            lg_ *= lim / ay;
        y *= lg_;
        lg_ += lg_rel_ * (1.f - lg_);
        return y;
    }

    void Spawn(const VoiceAnalysis &a, int64_t n, float ratio, float hz, float fr)
    {
        const float  pest   = a.Period();
        const double target = double(n) + double(pest / fr) - double(lat_);
        // A grain reads up to (len*fr) input samples starting len*fr/2
        // before its mark while the output advances len, so a mark at
        // n - 4 or earlier is always fully available.
        const VoiceAnalysis::Mark *m = a.Nearest(target, n - 4);
        if(m == nullptr)
        {
            next_ += double(a.p_fix_);
            return;
        }
        float  pout, gain;
        int    len;
        double start;
        if(!m->voiced)
        {
            // Unvoiced: no pitch to keep, so grains of 2 x 6 ms / fr are
            // taken right at the target time and overlapped by half: a
            // constant-sum Hann overlap-add that passes noise, consonants
            // and DC at their level, only formant-scaled.
            const int half = std::max(4, int(std::lround(float(a.p_fix_) / fr)));
            len            = 2 * half;
            pout           = float(half);
            const double c = double(n) + double(half) - double(lat_);
            start          = c - double(half) * double(fr);
            gain           = 1.f;
        }
        else
        {
            const float pin = m->period;
            pout            = std::max(hz > 0.f ? sr_ / hz : pin / ratio, 8.f);
            float outlen    = 2.f * pin / fr;
            outlen          = std::min(outlen, 4.f * pout); // cap overlap at 4
            len             = std::max(8, int(outlen + 0.5f));
            start           = double(m->pos) - 0.5 * double(len) * double(fr);
            // 1/sqrt(mean overlap): constant level for pulse-like input.
            // Floor at overlap 0.5 so far-down shifts (sparse grains) do
            // not raise peaks; the level match below does the rest.
            const float meanw = 0.5f * float(len) / pout;
            gain              = 1.f / std::sqrt(std::max(meanw, 0.5f));
        }
        if(start - 2.0 < double(a.Oldest()))
        {
            next_ += double(pout);
            return;
        }
        Grain *g = nullptr;
        for(Grain &c : grains_)
            if(!c.active)
            {
                g = &c;
                break;
            }
        if(g == nullptr) // all busy: replace the one nearest its end
        {
            g = &grains_[0];
            for(Grain &c : grains_)
                if(c.len - c.k < g->len - g->k)
                    g = &c;
        }
        const double fl = std::floor(start);
        g->active       = true;
        g->ipos         = int64_t(fl);
        g->frac         = float(start - fl);
        g->step         = fr;
        g->k            = 0;
        g->len          = len;
        g->c            = 1.f;
        g->s            = 0.f;
        const float ph  = 2.f * voice_detail::kPi / float(len);
        g->cd           = std::cos(ph);
        g->sd           = std::sin(ph);
        g->gain           = gain;
        next_ += double(pout);
    }

    float  sr_  = 48000.f;
    int    lat_ = 960;
    bool   started_ = false;
    double next_    = 0.0;
    Grain  grains_[kGrains];
    float  ke_ = 0.f, kup_ = 0.f, kdn_ = 0.f;
    float  ein_ = 0.f, eout_ = 0.f, agc_ = 1.f;
    int    agc_cnt_ = 0;
    float  pk_ = 0.f, pk_rel_ = 0.f, lg_ = 1.f, lg_rel_ = 0.f;
};

// Nearest allowed note. key 0: chromatic (A4 = 440 Hz equal temperament);
// key 1..12: major scale on A, Bb, B, C, Db, D, Eb, E, F, Gb, G, Ab.
inline float SnapHz(float hz, int key)
{
    if(!(hz > 0.f) || !(hz < 1e6f))
        return 0.f;
    const float midi = 69.f + 12.f * std::log2(hz / 440.f);
    float       note;
    if(key < 1 || key > 12)
        note = std::round(midi);
    else
    {
        static constexpr bool kMajor[12] = {true, false, true, false, true, true,
                                            false, true, false, true, false, true};
        const int root = (9 + key - 1) % 12; // A = pitch class 9
        const int base = int(std::floor(midi));
        float     best = 0.f, bd = 1e9f;
        for(int c = base - 2; c <= base + 3; ++c)
        {
            const int pc = ((c - root) % 12 + 12) % 12;
            if(!kMajor[pc])
                continue;
            const float dd = std::fabs(float(c) - midi);
            if(dd < bd)
            {
                bd   = dd;
                best = float(c);
            }
        }
        note = best;
    }
    return 440.f * std::exp2((note - 69.f) / 12.f);
}

} // namespace sp404fx
