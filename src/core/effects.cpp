// StereoChorus, Phaser, Overdrive, Mixer3, Mixer8, X-Fade, Pan, RingMod and WaveWrap.
// The lookup tables are in voice_output_tables.inc.
//
// As in filters.cpp the values on the fixed-point grid are integers
// here: words (Q23) in int32, accumulators in units of 2^-47 in int64. mv() limits and
// truncates to the word, rnd24() is mv(rnd()).
#include "core/effects.h"

#include <initializer_list>

#include "core/voice_output_tables.h"

#include <algorithm>

namespace syd
{
namespace
{
using dsp24::Acc;
using dsp24::Word;
namespace t = vo_tables;

constexpr Word maxf = dsp24::wordMax;

constexpr Acc hi (Acc w) noexcept { return w * (Acc { 1 } << 24); }
constexpr Word mv (Acc a) noexcept { return dsp24::accToWord (a); }
constexpr Acc mpy (Acc x, Acc y) noexcept { return x * y * 2; }
constexpr Word clampWord (Acc w) noexcept { return static_cast<Word> (std::clamp<Acc> (w, dsp24::wordMin, maxf)); }

template <std::size_t N>
void initDefaults (std::array<int, N>& values, const std::array<ParamInfo, N>& params) noexcept
{
    for (std::size_t i = 0; i < N; ++i)
        values[i] = params[i].defaultValue;
}

// X-Fade / Pan knob (v-64)/64, 127 -> exactly +1, as an accumulator.
constexpr Acc bipolar (int v) noexcept { return v >= 127 ? Acc { 1 } << 47 : Acc { v - 64 } << 41; }

// Gain pair of the linear X-Fade/Pan law: (1-F)/2 and (1+F)/2, truncated and limited.
constexpr Word halfMinus (Word f) noexcept { return clampWord ((Acc { 0x800000 } - f) >> 1); }
constexpr Word halfPlus (Word f) noexcept { return clampWord ((Acc { 0x800000 } + f) >> 1); }

// Non-restoring division in 'steps' steps, as on the DSP56303, followed by a shift
// left by 40, without the final correction.
Word divSteps (int64_t dividend, int64_t divisor, int steps) noexcept
{
    constexpr uint64_t m = (uint64_t { 1 } << 56) - 1;
    uint64_t acc = (static_cast<uint64_t> (dividend) << 24) & m;
    const uint64_t sv = (static_cast<uint64_t> (divisor) << 24) & m;
    uint64_t carry = 0;
    const uint64_t divisorSign = static_cast<uint64_t> (divisor >> 23) & 1;
    for (int i = 0; i < steps; ++i)
    {
        const uint64_t msb = (acc >> 55) & 1;
        const bool add = msb != divisorSign;
        acc = ((acc << 1) | carry) & m;
        const uint64_t h = add ? acc + sv : acc - sv;
        acc = (h & 0xffffffff000000ull) | (acc & 0xffffff);
        carry = ((acc >> 55) & 1) ? 0 : 1;
    }
    acc = (acc << 40) & m;
    const int64_t v = static_cast<int64_t> (acc >> 24);
    if (acc >> 55)
    {
        if (v - (int64_t { 1 } << 32) < -0x800000)
            return dsp24::wordMin;
        return dsp24::sext24 (v);
    }
    return static_cast<Word> (std::min<int64_t> (v, maxf));
}
} // namespace

// ---- StereoChorus -------------------------------------------------------------------

StereoChorus::StereoChorus (uint32_t startPhase) noexcept
{
    initDefaults (values, params);
    setParam (amount, values[amount]);
    reset (startPhase);
}

void StereoChorus::reset (uint32_t startPhase) noexcept
{
    buf = {};
    idx = 0;
    phase = startPhase & 0xffffff;
    taps = {};
    count = 0;
}

void StereoChorus::setParam (Param p, int v) noexcept
{
    if (p < 0 || p >= numParams)
        return;
    values[p] = detail::clampRaw (v, params[p].maxValue);
    detuneWord = 8 * values[detune];
    const Word a = detail::amount (values[amount]);
    wet = a;
    dry = maxf - (a >> 1);
}

StereoChorus::Word StereoChorus::word (Param p) const noexcept
{
    switch (p)
    {
        case detune: return 8 * values[detune];
        case amount: return detail::amount (values[amount]);
        default: return p >= 0 && p < numParams ? values[p] : 0;
    }
}

void StereoChorus::setWord (Param p, Word w) noexcept
{
    if (p == detune)
        detuneWord = w;
    else if (p == amount) // wet = A, dry = 1 - A/2 (both sides)
    {
        wet = w;
        dry = maxf - (w >> 1);
    }
}

void StereoChorus::controlTick() noexcept
{
    phase = (phase + static_cast<uint32_t> (detuneWord)) & 0xffffff;
    // Two taps per side; the right side runs 90 degrees later in the triangle.
    for (int side = 0; side < 2; ++side)
    {
        const Acc x0 = dsp24::sext24 (phase + (side ? 0x400000u : 0u));
        Acc p = x0 * 0x7e0000 * 2;                        // phase * 0.984375
        p = p < 0 ? -p : p;
        const Acc b1 = (Acc { 0x7e0000 } << 24) - p;      // 0.984375 - |p|
        const Acc b2 = (Acc { 0x100000 } << 24) + (p >> 24) * 0x600000 * 2; // 0.125 + 0.75 |p|
        taps[static_cast<std::size_t> (2 * side)] = { static_cast<int> (b1 >> 39), static_cast<int> (((b1 >> 24) & 0x7c00) >> 10) };
        taps[static_cast<std::size_t> (2 * side + 1)] = { static_cast<int> (b2 >> 39), static_cast<int> (((b2 >> 24) & 0x7c00) >> 10) };
    }
}

dsp24::Word StereoChorus::readTap (Tap tp) const noexcept
{
    const int i = (idx + tp.delay) & 0xff;
    const int32_t* h = &t::kChorusInterp[4 * tp.frac];
    const Word* x = &buf[static_cast<std::size_t> (i)];
    const Acc acc = mpy (h[0], x[0]) + mpy (h[1], x[1]) + mpy (h[2], x[2]) + mpy (h[3], x[3]);
    return mv (dsp24::rnd (acc));
}

StereoWord StereoChorus::processSample (Word in) noexcept
{
    if ((count++ & 3) == 0)
        controlTick();
    idx = (idx - 1) & 0xff;
    buf[static_cast<std::size_t> (idx)] = in;
    if (idx < 3)
        buf[static_cast<std::size_t> (idx + 256)] = in; // guard copy, so a read never wraps
    const Word t0 = readTap (taps[0]), t1 = readTap (taps[1]), t2 = readTap (taps[2]), t3 = readTap (taps[3]);
    if (values[bypass])
        return { in, in };
    const Acc d = mpy (dry, in);
    return { mv (d + mpy (wet, clampWord (Acc { t0 } + t1))), mv (d + mpy (wet, clampWord (Acc { t2 } + t3))) };
}

// ---- Phaser -------------------------------------------------------------------------

Phaser::Phaser() noexcept
{
    initDefaults (values, params);
    setParam (feedback, values[feedback]);
    reset();
}

void Phaser::reset() noexcept
{
    lfoPhase = 0;
    stP = {};
    stQ = {};
    fb = 0;
    g = 0;
    k = 0;
    count = 0;
}

void Phaser::setParam (Param p, int v) noexcept
{
    if (p < 0 || p >= numParams)
        return;
    values[p] = detail::clampRaw (v, params[p].maxValue);
    for (const Param q : { rate, cfMod, centerFreq, spreadMod, spread, depth, inputLevel, feedback })
        setWord (q, word (q));
}

Phaser::Word Phaser::word (Param p) const noexcept
{
    switch (p)
    {
        case rate: return t::kPhaserRate[values[rate]];
        case cfMod: return detail::amount (values[cfMod]);
        case centerFreq: return t::kPhaserCenter[values[centerFreq]];
        case spreadMod: return detail::amount (values[spreadMod]);
        case spread: return values[spread] >= 127 ? 0x200000 : values[spread] << 14;
        case depth: return detail::amount (values[depth]);
        case inputLevel: return t::kLevel[values[inputLevel]];
        case feedback: return values[feedback] == 0 ? -0x3fffff : (values[feedback] << 16) - 0x400000;
        default: return p >= 0 && p < numParams ? values[p] : 0;
    }
}

void Phaser::setWord (Param p, Word w) noexcept
{
    switch (p)
    {
        case rate: rateWord = w; break;
        case cfMod: cfModWord = w; break;
        case centerFreq: centerWord = w; break;
        case spreadMod: spreadModWord = w; break;
        case spread: spreadWord = w; break;
        case depth: depthWord = w; break;
        case inputLevel: lvl = w; break;
        case feedback: feedbackWords (w); break;
        default: break;
    }
}

// Feedback: f = (v-64)/128; coefficient 1.98 f; dry/wet rebalance.
void Phaser::feedbackWords (Word fw) noexcept
{
    const int64_t f = fw;
    const auto mul = [] (int64_t a, int64_t b) { return ((a * b) >> 24) * 2; };
    fbCoef = static_cast<Word> (mul (f, 0xfd70a4));
    if (f >= 0)
    {
        const int64_t m = mul (f, 0x266666);
        dryWord = static_cast<Word> (0x400000 - m);
        wetWord = static_cast<Word> (std::min<int64_t> (m + 0x400000, maxf));
    }
    else
    {
        dryWord = static_cast<Word> (f + 0x400000);
        wetWord = static_cast<Word> (std::min<int64_t> (0x400000 - f, maxf));
    }
}

void Phaser::controlTick (Word cfModIn, Word spreadModIn) noexcept
{
    const Acc ph = dsp24::sext24 (lfoPhase);
    const Acc tri = (2 * (ph < 0 ? -ph : ph) - 0x800000) >> 2; // (2|phase| - 1)/4
    lfoPhase = (lfoPhase + static_cast<uint32_t> (rateWord)) & 0xffffff;
    Acc a = mpy (cfModWord, cfModIn);
    if (values[lfo])
        a += mpy (depthWord, tri);
    a = std::clamp<Acc> (a * 4, -(Acc { 1 } << 47), hi (maxf));
    // g multiplier 2^(s/128/12) from the shared exp tables, s = floor(64 * 128 a).
    const Acc s = a >> 34;
    const Word e = mv (mpy (t::kExpSemitone[0xbc + (s >> 7)], t::kExpFine[s & 127]));
    g = mv (std::max (mpy (centerWord, e) * 128, hi (0x00d677)));
    const Acc kk = (hi (spreadWord) + mpy (spreadModWord, spreadModIn)) * 4;
    k = mv (std::max (kk, hi (0x030000)));
}

dsp24::Word Phaser::processSample (Word in, Word cfModIn, Word spreadModIn) noexcept
{
    if ((count++ & 3) == 0)
        controlTick (cfModIn, spreadModIn);
    const Word c = mv (hi (k) - (mpy (k, g) >> 1));
    const Acc xl = mpy (in, lvl);
    const Word xin = mv (xl);
    Acc u = (xl >> 3) + mpy (fbCoef, fb);
    const int tapAt = values[peaks];
    Word tap = 0;
    for (int i = 0; i < 6; ++i)
    {
        const auto si = static_cast<std::size_t> (i);
        const Word q = stQ[si];
        const Acc pn = hi (stP[si]) + mpy (g, q);       // integrator (LP)
        const Word w = mv (u - 2 * mpy (c, q) - pn);   // HP
        const Word qn = mv (hi (q) + mpy (g, w));      // integrator (BP)
        stP[si] = mv (pn);
        stQ[si] = qn;
        u = pn + hi (w) - 2 * mpy (c, qn);             // allpass output
        if (i == tapAt)
            tap = mv (u);
    }
    fb = tap;
    if (values[bypass])
        return xin;
    return mv (mpy (wetWord, tap) * 8 + mpy (xin, dryWord));
}

// ---- Overdrive ----------------------------------------------------------------------

Overdrive::Overdrive() noexcept
{
    initDefaults (values, params);
    reset();
}

void Overdrive::reset() noexcept
{
    T = maxf;
    A = 0;
    c = 0x1000;
    count = 0;
}

void Overdrive::setParam (Param p, int v) noexcept
{
    if (p < 0 || p >= numParams)
        return;
    values[p] = detail::clampRaw (v, params[p].maxValue);
    setWord (p, word (p));
}

Overdrive::Word Overdrive::word (Param p) const noexcept
{
    if (p == overdrive)
        return values[overdrive] >= 127 ? 0x200000 : values[overdrive] << 14;
    return detail::amount (values[overdriveMod]);
}

void Overdrive::setWord (Param p, Word w) noexcept { (p == overdrive ? odWord : maWord) = w; }

void Overdrive::controlTick (Word modIn) noexcept
{
    const Acc a = (hi (odWord) + mpy (maWord, modIn)) * 4;
    if (a <= hi (0x080000)) // A <= 1/16: no clipping, out = x + 2048 A^3 (x - x^3)
    {
        A = mv (std::max<Acc> (a, 0));
        T = maxf;
        c = mv (mpy (A, mv (mpy (A, A)))) + 0x1000;
    }
    else                   // threshold T = (1/16)/A
    {
        A = mv (std::min (a, hi (maxf)));
        T = divSteps (0x080000, A, 8);
        c = static_cast<Word> ((int64_t { A } * 3) >> 8);
    }
}

dsp24::Word Overdrive::processSample (Word in, Word modIn) noexcept
{
    if ((count++ & 3) == 0)
        controlTick (modIn);
    Word b;
    if ((T < 0 ? -Acc { T } : T) >= (in < 0 ? -Acc { in } : in))
    {
        const Word ax = mv (mpy (A, in));
        b = mv ((mpy (c, in) - mpy (mv (mpy (ax, ax)), ax)) * 2048);
    }
    else
        b = in > 0 ? maxf : dsp24::wordMin;
    return mv (mpy (std::max<Word> (T, 0x200000), b));
}

// ---- Mixer3 / Mixer8 ----------------------------------------------------------------

Mixer3::Mixer3() noexcept
{
    initDefaults (values, params);
    for (std::size_t i = 0; i < 3; ++i)
        gains[i] = t::kLevel[values[i]];
}

void Mixer3::setParam (Param p, int v) noexcept
{
    if (p < 0 || p >= numParams)
        return;
    values[p] = detail::clampRaw (v, params[p].maxValue);
    gains[static_cast<std::size_t> (p)] = t::kLevel[values[p]];
}

Mixer3::Word Mixer3::word (Param p) const noexcept { return p >= 0 && p < numParams ? t::kLevel[values[p]] : 0; }

void Mixer3::setWord (Param p, Word w) noexcept
{
    if (p >= 0 && p < numParams)
        gains[static_cast<std::size_t> (p)] = w;
}

dsp24::Word Mixer3::processSample (Word in1, Word in2, Word in3) const noexcept
{
    Acc acc = mpy (in1, gains[0]) + mpy (in2, gains[1]) + mpy (in3, gains[2]);
    acc = std::clamp<Acc> (acc, -(Acc { 1 } << 47), hi (maxf));
    return static_cast<Word> (dsp24::rnd (acc) >> 24);
}

Mixer8::Mixer8() noexcept
{
    initDefaults (values, params);
    for (std::size_t i = 0; i < 8; ++i)
        gains[i] = t::kLevel[values[i]];
}

void Mixer8::setParam (Param p, int v) noexcept
{
    if (p < 0 || p >= numParams)
        return;
    values[p] = detail::clampRaw (v, params[p].maxValue);
    if (p < minus6db)
        gains[static_cast<std::size_t> (p)] = t::kLevel[values[p]];
}

Mixer8::Word Mixer8::word (Param p) const noexcept { return p >= 0 && p < minus6db ? t::kLevel[values[p]] : (p == minus6db ? values[p] : 0); }

void Mixer8::setWord (Param p, Word w) noexcept
{
    if (p >= 0 && p < minus6db)
        gains[static_cast<std::size_t> (p)] = w;
}

dsp24::Word Mixer8::processSample (const Word* in8) const noexcept
{
    Acc acc = 0;
    for (std::size_t i = 0; i < 8; ++i)
        acc += mpy (in8[i], gains[i]);
    Acc w = dsp24::rnd (acc) >> 24;
    if (values[minus6db])
        w >>= 1;
    return clampWord (w);
}

// ---- X-Fade / Pan -------------------------------------------------------------------

namespace
{
// Bipolar knob word of X-Fade, Pan and RingMod: (v << 14) - 1/8, 127 -> 1/8 (the audio
// part scales the sum by 8); RingMod has no 127 case.
constexpr Word bipolarWord (int v, bool case127 = true) noexcept
{
    return case127 && v >= 127 ? 0x100000 : (v << 14) - 0x100000;
}
} // namespace

void XFade::setParam (Param p, int v) noexcept
{
    if (p >= 0 && p < numParams)
    {
        values[p] = detail::clampRaw (v, params[p].maxValue);
        words[p] = word (p);
    }
}

XFade::Word XFade::word (Param p) const noexcept
{
    return p == crossfade ? bipolarWord (values[crossfade]) : detail::amount (values[mod]);
}

void XFade::setWord (Param p, Word w) noexcept
{
    if (p >= 0 && p < numParams)
        words[p] = w;
}

std::array<dsp24::Word, 2> XFade::gains (int crossfade) noexcept
{
    const Word F = mv (bipolar (detail::clampRaw (crossfade, 127)));
    return { halfMinus (F), halfPlus (F) };
}

dsp24::Word XFade::processSample (Word in1, Word in2, Word modIn) const noexcept
{
    // The sum is limited to a word and its low part cleared.
    const Word F = mv ((hi (words[crossfade]) + mpy (words[mod], modIn)) * 8);
    return mv (dsp24::rnd (mpy (in1, halfMinus (F)) + mpy (in2, halfPlus (F))));
}

void Pan::setParam (Param p, int v) noexcept
{
    if (p >= 0 && p < numParams)
    {
        values[p] = detail::clampRaw (v, params[p].maxValue);
        words[p] = word (p);
    }
}

Pan::Word Pan::word (Param p) const noexcept
{
    return p == pan ? bipolarWord (values[pan]) : detail::amount (values[panMod]);
}

void Pan::setWord (Param p, Word w) noexcept
{
    if (p >= 0 && p < numParams)
        words[p] = w;
}

StereoWord Pan::processSample (Word in, Word modIn) const noexcept
{
    const Word P = mv ((hi (words[pan]) + mpy (words[panMod], modIn)) * 8);
    return { mv (mpy (in, halfMinus (P))), mv (mpy (in, halfPlus (P))) };
}

void RingMod::setParam (Param p, int v) noexcept
{
    if (p >= 0 && p < numParams)
    {
        values[p] = detail::clampRaw (v, params[p].maxValue);
        words[p] = word (p);
    }
}

RingMod::Word RingMod::word (Param p) const noexcept
{
    return p == depth ? bipolarWord (values[depth], false) : values[depthMod] << 16;
}

void RingMod::setWord (Param p, Word w) noexcept
{
    if (p >= 0 && p < numParams)
        words[p] = w;
}

dsp24::Word RingMod::processSample (Word in, Word mod, Word depthModIn) const noexcept
{
    // depth word (v << 14) - 1/8 and MA word v << 16 (no 127 case); multiply-accumulate, shift
    // left by 3, then D is limited to a word, its low part cleared.
    const Word D = mv ((hi (words[depth]) + mpy (words[depthMod], depthModIn)) * 8);
    const Word ring = mv (mpy (in, mod) * 4);
    return mv (dsp24::rnd (mpy (in, halfMinus (D)) + mpy (halfPlus (D), ring)));
}

void WaveWrap::setParam (Param p, int v) noexcept
{
    if (p >= 0 && p < numParams)
    {
        values[p] = detail::clampRaw (v, params[p].maxValue);
        words[p] = word (p);
    }
}

// Wrap gain: 0x20000 + 15480 v; Wrap MA: v << 16, 127 -> 0x7fffff.
WaveWrap::Word WaveWrap::word (Param p) const noexcept
{
    return p == wrap ? 0x20000 + 15480 * values[wrap] : detail::amount (values[wrapMod]);
}

void WaveWrap::setWord (Param p, Word w) noexcept
{
    if (p >= 0 && p < numParams)
        words[p] = w;
}

dsp24::Word WaveWrap::processSample (Word in, Word modIn) const noexcept
{
    // a = wrap word + MA mod, shifted left by 2, at least 1/16, moved to a word (limited);
    // t = word * in, shifted left by 6; b = a1 (t wrapped into [-1, 1)); bit 48 of |t| - 1 set:
    // b as is, clear: -b; out = b shifted right by 2.
    const Word w0 = words[wrap];
    const Word ma = words[wrapMod];
    Acc a = dsp24::asl (dsp24::mac (hi (w0), ma, modIn), 2);
    if (a < hi (0x080000))
        a = hi (0x080000);
    const Acc t = dsp24::asl (dsp24::mpy (mv (a), in), 6);
    Acc b = hi (dsp24::sext24 (t >> 24));
    const Acc d = dsp24::wrap56 (dsp24::accAbs (t) - hi (0x800000));
    if (((d >> 48) & 1) == 0)
        b = -b;
    return mv (dsp24::asr (b, 2));
}
} // namespace syd
