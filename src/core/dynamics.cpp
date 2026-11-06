// Compressor, Expander and Amplifier. The lookup tables are in voice_output_tables.inc.
#include "core/dynamics.h"

#include "core/voice_output_tables.h"

#include <algorithm>

namespace syd
{
namespace
{
using dsp24::Acc;
using dsp24::Word;
namespace t = vo_tables;

constexpr Acc hi (Acc w) noexcept { return w * (Acc { 1 } << 24); } // word into a1
constexpr Word lim (Acc a) noexcept { return dsp24::accToWord (a); }
constexpr Acc mpy (Acc x, Acc y) noexcept { return x * y * 2; }
constexpr Acc s56 (Acc a) noexcept { return dsp24::wrap56 (a); }
constexpr Acc shl (Acc a, int n) noexcept { return detail::shl (a, n); }
constexpr Acc absW (Word w) noexcept { return w < 0 ? -static_cast<Acc> (w) : w; }

// Leading-bit count as the DSP56303 clb instruction: 0 for 0.5 <= |acc| < 1, -1 per
// extra leading bit, +k with the extension in use.
int clb (Acc acc) noexcept
{
    if (acc == 0)
        return 0;
    uint64_t v = static_cast<uint64_t> (acc >= 0 ? acc : ~acc) & ((uint64_t { 1 } << 56) - 1);
    if (v == 0)
        return -46;
    int bits = 0;
    while (v)
    {
        ++bits;
        v >>= 1;
    }
    return bits - 1 - 46;
}

// Detector and log: peak follower with instant attack and release (state env, release
// coefficient -k in negRelease), floor 0x80, then a piecewise linear log2. Returns
// Lg = (log2(env) + 16) / 16 as an accumulator.
Acc peakAndLog (Word& env, Word negRelease, Word det) noexcept
{
    constexpr Word floorWord = 0x80;
    Acc a = hi (absW (det)) - hi (env);
    const Word d = lim (a);
    a = a >= 0 ? hi (env) + hi (d) : hi (env) - mpy (negRelease, d);
    env = lim (a);
    if (a - hi (floorWord) < 0)
        a = hi (floorWord);
    const int e = clb (a);
    a >>= ((e + 22) & 0x3f);
    Acc b = -hi (1);                                  // b1 = -1
    b = (b & ~Acc { 0xffffff }) | (a & 0xffffff);     // mantissa into b0
    b = b + hi (e + 22) - hi (6);
    return s56 (shl (b, 19));
}

// Gain 2^(-16 GR) from the 64-pair table (value, slope) with linear interpolation.
Acc expGain (Acc b) noexcept
{
    constexpr Acc tableBase = 0x700;
    b >>= 17;
    const Acc b1 = (((b >> 24) & 0xffffff) << 1) & 0xffffff;
    b = s56 ((b & ~(Acc { 0xffffff } << 24)) | (b1 << 24));
    b += hi (tableBase);
    // The gain reduction is in [0, 1), so the index is an even number 0..126. The clamp
    // only keeps the table access in range.
    const int idx = std::clamp (static_cast<int> (((b >> 24) & 0xffffff) - tableBase), 0, 126);
    const Acc f = (b & 0xffffff) >> 1;
    return hi (t::kDynExp2[idx]) - mpy (f, t::kDynExp2[idx + 1]);
}

// Ratio value 0..66 -> ratio * 10.
int ratio10 (int v) noexcept
{
    const bool big = v >= 35;
    const int r = big ? v - 35 : v;
    const int x = r < 10 ? r + 10 : (r < 25 ? 2 * r : 5 * r - 75);
    return big ? x * 10 : x;
}

constexpr Word maxWord = dsp24::wordMax;
} // namespace

// ---- Compressor ---------------------------------------------------------------------

Compressor::Compressor() noexcept
{
    for (int i = 0; i < numParams; ++i)
        values[static_cast<std::size_t> (i)] = params[static_cast<std::size_t> (i)].defaultValue;
    negAttack = -t::kDynAttack[values[attack]];
    negRelease = -t::kDynRelease[values[release]];
    writeGainComputer();
    reset();
}

void Compressor::reset() noexcept
{
    env = 0;
    gr = 0;
    ledFlag = 1;
    limEnv = 0;
}

void Compressor::setParam (Param p, int value) noexcept
{
    if (p < 0 || p >= numParams)
        return;
    value = detail::clampRaw (value, params[p].maxValue);
    values[p] = value;
    switch (p)
    {
        case attack: negAttack = -t::kDynAttack[value]; break;
        case release: negRelease = -t::kDynRelease[value]; break;
        case threshold:
        case ratio:
        case refLevel:
        case limiter: writeGainComputer(); break;
        default: break; // SC Active, SC Monitor, Bypass are read per sample
    }
}

// Gain computer setup: threshold, limiter and the
// makeup in 0.1 dB, levels as (dB + 84) / 96, slope 1 - 1/R.
void Compressor::writeGainComputer() noexcept
{
    const int thr = (values[threshold] - 30) * 10;
    const int r10 = ratio10 (values[ratio]);
    int limit = (values[limiter] - 12) * 10;
    const int ref = (values[refLevel] - 30) * 10;
    int makeup = 0;
    if (ref > thr)
    {
        const int dd = ref - thr;
        makeup = std::min (dd - dd * 10 / r10, 420);
    }
    limit -= makeup;
    thresholdWord = static_cast<Word> (std::min<int64_t> (maxWord, (int64_t { thr + 840 } << 19) / 60));
    slopeWord = dsp24::sext24 (0x800000 - 0x5000000 / r10);
    limiterWord = static_cast<Word> (std::min<int64_t> (maxWord, (int64_t { limit + 840 } << 19) / 60));
    const int d2 = 420 - makeup;
    int64_t g = int64_t { t::kDynMakeup[d2 % 60] } >> (d2 / 60);
    if (g == 0x40000000)
        g = 0x3fffffff;
    makeupWord = static_cast<Word> (g >> 7);
    makeupTenths = makeup;
}

Compressor::Word Compressor::word (Param p) const noexcept
{
    switch (p)
    {
        case attack: return -t::kDynAttack[values[attack]];
        case release: return -t::kDynRelease[values[release]];
        default: return p >= 0 && p < numParams ? values[p] : 0;
    }
}

void Compressor::setWord (Param p, Word w) noexcept
{
    if (p == attack)
        negAttack = w;
    else if (p == release)
        negRelease = w;
}

StereoWord Compressor::processSample (Word left, Word right, Word side) noexcept
{
    Word det = absW (right) >= absW (left) ? right : left;
    if (values[scActive])
        det = side;
    const Acc lg = peakAndLog (env, negRelease, det);
    Acc a = lg - hi (thresholdWord); // level over the threshold
    if (a <= 0)
        a = 0;
    Acc b = lg - hi (limiterWord);   // level over the limiter
    if (b <= 0)
        b = 0;
    const Word x1 = negRelease;
    a = mpy (slopeWord, lim (a));    // gain reduction target
    b -= hi (limEnv);                // limiter envelope: instant attack, release
    const Word d = lim (b);
    const bool bNeg = b < 0;
    b = hi (limEnv);
    b = bNeg ? b - mpy (d, x1) : b + hi (d);
    a -= hi (gr);                    // gain reduction smoother: attack up, release down
    const bool aNeg = a < 0;
    limEnv = lim (b);
    const Word d2 = lim (a);
    a = hi (gr);
    a = aNeg ? a - mpy (x1, d2) : a - mpy (d2, negAttack);
    if (a >= b)
        b = a;
    else
        ledFlag = 0;
    gr = lim (a);
    const Acc g = expGain (b);
    const Word gl = lim (values[bypass] ? Acc { 1 } << 40 : mpy (makeupWord, lim (g)));
    if (values[scMonitor])
        return { side, side };
    return { lim (s56 (shl (mpy (gl, left), 7))), lim (s56 (shl (mpy (right, gl), 7))) };
}

// ---- Expander -----------------------------------------------------------------------

Expander::Expander() noexcept
{
    for (int i = 0; i < numParams; ++i)
        setParam (static_cast<Param> (i), params[static_cast<std::size_t> (i)].defaultValue);
    reset();
}

void Expander::reset() noexcept
{
    env = 0;
    holdCounter = 0;
    gr = 0;
    ledFlag = 1;
    gateEnv = 0;
}

void Expander::setParam (Param p, int value) noexcept
{
    if (p < 0 || p >= numParams)
        return;
    value = detail::clampRaw (value, params[p].maxValue);
    values[p] = value;
    switch (p)
    {
        case attack: negAttack = -t::kDynAttack[value]; break;
        case release: negRelease = -t::kDynRelease[value]; break;
        case threshold: thresholdWord = std::min<Word> (maxWord, static_cast<Word> ((int64_t { value } << 23) / 96)); break;
        case ratio: ratioWord = dsp24::sext24 (0x10000 - (ratio10 (value) << 16) / 10); break;
        case gate: gateWord = std::min<Word> (maxWord, static_cast<Word> ((int64_t { value } << 23) / 96)); break;
        case gateHold: holdSamples = value == 0 ? 1 : value * 384; break;
        default: break;
    }
}

Expander::Word Expander::word (Param p) const noexcept
{
    switch (p)
    {
        case attack: return -t::kDynAttack[values[attack]];
        case release: return -t::kDynRelease[values[release]];
        default: return p >= 0 && p < numParams ? values[p] : 0;
    }
}

void Expander::setWord (Param p, Word w) noexcept
{
    if (p == attack)
        negAttack = w;
    else if (p == release)
        negRelease = w;
}

StereoWord Expander::processSample (Word left, Word right, Word side) noexcept
{
    Word det = absW (right) >= absW (left) ? right : left;
    if (values[scActive])
        det = side;
    const Acc lg = peakAndLog (env, negRelease, det);
    const Word x1 = negRelease;
    Acc b = lg - hi (thresholdWord); // level under the threshold (<= 0)
    if (b >= 0)
        b = 0;
    const bool aboveGate = lg - hi (gateWord) >= 0;
    Acc a = aboveGate ? hi (holdSamples) : hi (holdCounter);
    a -= hi (1);                     // hold counter - 1
    const Word under = lim (b);
    Acc gateTarget = 0;
    if (a < 0)
    {
        a = 0;
        gateTarget = hi (maxWord);   // counter ran out: gate closed
    }
    holdCounter = lim (a);
    a = s56 (shl (mpy (ratioWord, under), 7)); // expansion GR = (R - 1) |under|
    b = gateTarget - hi (gateEnv);   // gate envelope: opens at once, closes with release
    const Word d = lim (b);
    const bool bNeg = b < 0;
    b = hi (gateEnv);
    b = bNeg ? b + hi (d) : b - mpy (d, x1);
    a = hi (lim (a));
    a -= hi (gr);
    const bool aNeg = a < 0;
    gateEnv = lim (b);
    const Word d2 = lim (a);
    a = hi (gr);
    a = aNeg ? a - mpy (d2, negAttack) : a - mpy (x1, d2);
    if (a >= b)
        b = a;
    else
        ledFlag = 0;
    gr = lim (a);
    const Word gl = lim (values[bypass] ? Acc { 0x7f } << 40 : expGain (b)); // Bypass: 0.9921875
    if (values[scMonitor])
        return { side, side };
    return { lim (mpy (gl, left)), lim (mpy (right, gl)) };
}

// ---- Amplifier ----------------------------------------------------------------------

Word Amplifier::gainWord (int v) noexcept { return t::kAmpGain[detail::clampRaw (v, 127)]; }

void Amplifier::setParam (Param, int v) noexcept
{
    value = detail::clampRaw (v, 127);
    g = gainWord (value);
}

Word LevMult::gainWord (int gain, int polarity) noexcept
{
    // Unipolar: row v; bipolar mirrors around 64.
    gain = detail::clampRaw (gain, 127);
    if (polarity != 0)
        return t::kLevel[gain];
    if (gain < 64)
        return -t::kLevel[gain == 0 ? 127 : 2 * (64 - gain)];
    return t::kLevel[gain == 127 ? 127 : 2 * gain - 128];
}

void LevMult::set (int gain, int polarity) noexcept { g = gainWord (gain, polarity); }
} // namespace syd
