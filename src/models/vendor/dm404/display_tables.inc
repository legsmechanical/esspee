// The unit's scales for the parameters that are not a straight line: what
// its display reads at a handful of raw values (0-255), joined by straight
// lines in dB or in log frequency. Within 0.7 dB / 3 % of the display.
#pragma once

#include <cmath>

namespace sp404fx {

struct ScalePoint
{
    float raw, value;
};

template <size_t N>
inline float ScaleAt(const ScalePoint (&pts)[N], int raw, bool log_domain)
{
    const float x = float(raw < 0 ? 0 : raw > 255 ? 255 : raw);
    size_t      k = 0;
    while(k + 2 < N && x > pts[k + 1].raw)
        k++;
    const float t = (x - pts[k].raw) / (pts[k + 1].raw - pts[k].raw);
    if(log_domain)
        return pts[k].value * std::pow(pts[k + 1].value / pts[k].value, t);
    return pts[k].value + (pts[k + 1].value - pts[k].value) * t;
}

// Isolator LOW / MID / HIGH, dB. Raw 0 is -INF and is handled by the model.
constexpr ScalePoint kIsoDb[] = {{1, -47.9f}, {2, -41.9f}, {4, -35.8f}, {8, -29.6f}, {16, -23.3f},
                                 {32, -16.6f}, {64, -9.2f}, {96, -4.3f}, {130, 0.f},  {160, 3.1f},
                                 {192, 6.3f},  {224, 9.3f}, {255, 12.f}};
// SBF GAIN, dB. Raw 0 is -INF.
constexpr ScalePoint kLevelDb[] = {{1, -53.f},   {8, -48.5f},  {16, -44.f},  {32, -36.9f}, {64, -28.1f}, {96, -23.f},
                                   {128, -18.6f}, {160, -13.f}, {192, -5.7f}, {214, 0.f},   {255, 10.f}};
// Crusher FILTER, Hz.
constexpr ScalePoint kCrusherHz[] = {{0, 331.f},    {32, 625.f},   {64, 1190.f},   {96, 2278.f},  {128, 4288.f},
                                     {160, 7564.f}, {192, 11577.f}, {224, 14541.f}, {255, 15392.f}};
// Delay TIME, ms (TimeCtrlDly, Tape Echo, DJFX Delay, Zan-Zou's mid delay).
constexpr ScalePoint kDelayMs[] = {{0, 10.f}, {32, 39.f}, {64, 79.f}, {96, 131.f}, {128, 201.f}, {160, 294.f}, {192, 419.f}, {224, 586.f}, {255, 800.f}};
// Wah and Tremolo/Pan RATE with SYNC on, bars per cycle.
constexpr ScalePoint kRateBars[] = {{0, 1.f},      {32, 0.675f},  {64, 0.492f}, {96, 0.364f},  {128, 0.266f}, {160, 0.186f},
                                    {192, 0.118f}, {224, 0.06f},  {240, 0.034f}, {248, 0.022f}, {255, 0.01f}};

} // namespace sp404fx
