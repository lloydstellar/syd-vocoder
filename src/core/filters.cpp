// FilterA..F, EqShelving, EqMid and VocalFilter. The lookup tables are in
// voice_output_tables.inc.
//
// The values lie on the DSP's fixed-point grid and are kept as integers: words (Q23) in
// int32, accumulators in units of 2^-47 in int64.
// mv() limits and truncates to the word, rnd() is convergent
// rounding to the word grid (no limit), lim56() limits to 56 bits, asr1 a shift right by one.
#include "core/filters.h"

#include "core/voice_output_tables.h"

#include <algorithm>

namespace syd
{
namespace
{
using dsp24::Acc;
using dsp24::Word;
namespace t = vo_tables;

constexpr Word one = dsp24::wordMax; // 1 - 2^-23

constexpr Acc hi (Acc w) noexcept { return w * (Acc { 1 } << 24); }
constexpr Word mv (Acc a) noexcept { return dsp24::accToWord (a); }
constexpr Acc rnd (Acc a) noexcept { return dsp24::rnd (a); }
constexpr Acc mpy (Acc x, Acc y) noexcept { return x * y * 2; }
constexpr Acc lim56 (Acc a) noexcept
{
    return std::clamp (a, -(Acc { 1 } << 47), (Acc { 1 } << 47) - 1);
}

// Fractional multiply ((a*b) >> 24) << 1 and divide ((a>>1) << 32) / b >> 8 of the
// parameter laws, on Q23 integers in 32-bit longs.
constexpr int64_t lawMul (int64_t a, int64_t b) noexcept { return ((a * b) >> 24) * 2; }
constexpr int64_t lawDiv (int64_t a, int64_t b) noexcept
{
    const int64_t n = (a >> 1) * (int64_t { 1 } << 32);
    int64_t q = (n < 0 ? -n : n) / (b < 0 ? -b : b);
    if ((n < 0) != (b < 0))
        q = -q;
    const auto q32 = static_cast<int32_t> (static_cast<uint32_t> (static_cast<uint64_t> (q)));
    return q32 >> 8;
}

// Pitch to coefficient: f0 * 2^(p/12), p = 128 * acc
// semitones in 1/128 steps, from the shared exp tables; 1 - 2^-23 on overflow.
// Returns an accumulator (not truncated).
Acc expCoef (Word f0, Acc acc) noexcept
{
    const Acc a1 = std::clamp<Acc> (acc >> 24, dsp24::wordMin, dsp24::wordMax);
    const int semi = static_cast<int> (a1 >> 16);    // -128..127
    const int fine = static_cast<int> ((a1 >> 9) & 127);
    const Word a = mv (mpy (f0, t::kExpFine[fine]));
    const Acc p = mpy (a, t::kExpSemitone[semi + 128]) * 4096;
    const Acc w = dsp24::wrap56 (p);
    const bool over = w != p || w < 0 || w >= (Acc { 1 } << 47);
    return over ? hi (one) : w;
}

// 4 * (sum of products), shifted left by 2 and limited to 56 bits.
constexpr Acc pitchAcc (Acc sum) noexcept { return lim56 (sum * 4); }

template <std::size_t N>
void initDefaults (std::array<int, N>& values, const std::array<ParamInfo, N>& params) noexcept
{
    for (std::size_t i = 0; i < N; ++i)
        values[i] = params[i].defaultValue;
}
} // namespace

// ---- FilterA ------------------------------------------------------------------------

void FilterA::setParam (Param, int v) noexcept
{
    value = detail::clampRaw (v, 127);
    cx = t::kFilterPole[value];
    cy = one - cx;
}

FilterA::Word FilterA::word (Param) const noexcept { return t::kFilterPole[value]; }

// Parameter write: X = w, Y = 0x7fffff - w.
void FilterA::setWord (Param, Word w) noexcept
{
    cx = w;
    cy = one - w;
}

dsp24::Word FilterA::processSample (Word x) noexcept
{
    y = mv (rnd (mpy (x, cy) + mpy (cx, y)));
    return y;
}

// ---- FilterB ------------------------------------------------------------------------

void FilterB::setParam (Param, int v) noexcept
{
    value = detail::clampRaw (v, 127);
    p = t::kFilterPole[value];
    c = (p + one) >> 1;
}

FilterB::Word FilterB::word (Param) const noexcept { return t::kFilterPole[value]; }

// Parameter write: c = (w + 0x7fffff) >> 1, p = w.
void FilterB::setWord (Param, Word w) noexcept
{
    p = w;
    c = (w + one) >> 1;
}

dsp24::Word FilterB::processSample (Word x) noexcept
{
    const Acc a = hi (s) + mpy (x, c);
    const Acc b = -mpy (x, c) + mpy (mv (a), p);
    s = mv (b);
    return mv (a);
}

// ---- FilterC ------------------------------------------------------------------------

FilterC::FilterC() noexcept
{
    initDefaults (values, params);
    setParam (frequency, values[frequency]);
}

void FilterC::setParam (Param p, int v) noexcept
{
    if (p < 0 || p >= numParams)
        return;
    values[p] = detail::clampRaw (v, params[p].maxValue);
    f = t::kSvfFreq[values[frequency]];
    const int64_t r = detail::amount (values[resonance]);
    d = static_cast<Word> (one - lawMul (r, 0x7eb852)); // d = 1 - 0.99 r
    d2 = static_cast<Word> (lawMul (d, d));
    d2f = mv (mpy (d2, f));
}

FilterC::Word FilterC::word (Param p) const noexcept
{
    switch (p)
    {
        case frequency: return t::kSvfFreq[values[frequency]];
        case resonance: return detail::amount (values[resonance]);
        default: return p >= 0 && p < numParams ? values[p] : 0;
    }
}

void FilterC::setWord (Param p, Word w) noexcept
{
    if (p == frequency)
        f = w;
    else if (p == resonance) // d = 1 - 0.99 r, d^2
    {
        d = static_cast<Word> (one - lawMul (w, 0x7eb852));
        d2 = static_cast<Word> (lawMul (d, d));
    }
    else
        return;
    d2f = mv (mpy (d2, f));
}

MultimodeOut FilterC::processSample (Word x) noexcept
{
    MultimodeOut o;
    Acc b = values[gainComp] ? mpy (d, x) : hi (x);
    const Acc a = hi (A) + mpy (B, f);
    o.bp = B;
    b -= a;
    o.lp = mv (a);
    b = b - mpy (d2, B) - mpy (d2, B) + mpy (d2f, B);
    o.hp = mv (b);
    b = hi (B) + mpy (o.hp, f);
    A = o.lp;
    B = mv (b);
    return o;
}

// ---- FilterD ------------------------------------------------------------------------

FilterD::FilterD() noexcept
{
    initDefaults (values, params);
    setParam (frequency, values[frequency]);
    reset();
}

void FilterD::reset() noexcept
{
    L = B = 0;
    F = r2 = D = 0;
    count = 0;
}

void FilterD::setParam (Param p, int v) noexcept
{
    if (p < 0 || p >= numParams)
        return;
    values[p] = detail::clampRaw (v, params[p].maxValue);
    f0 = t::kSvfFreq[values[frequency]];
    kbtWord = detail::amount (values[kbt]);
    fmaWord = detail::amount (values[freqMod]);
    const int res = values[resonance];
    r = res >= 127 ? one : (res << 16) + 0xffff;
    gin = one - (r >> 1); // input gain 1 - r/2
}

FilterD::Word FilterD::word (Param p) const noexcept
{
    switch (p)
    {
        case frequency: return t::kSvfFreq[values[frequency]];
        case kbt: return detail::amount (values[kbt]);
        case freqMod: return detail::amount (values[freqMod]);
        case resonance: return values[resonance] >= 127 ? one : (values[resonance] << 16) + 0xffff;
        default: return p >= 0 && p < numParams ? values[p] : 0;
    }
}

void FilterD::setWord (Param p, Word w) noexcept
{
    switch (p)
    {
        case frequency: f0 = w; break;
        case kbt: kbtWord = w; break;
        case freqMod: fmaWord = w; break;
        case resonance: // r and the input gain 1 - r/2
            r = w;
            gin = one - (w >> 1);
            break;
        default: break;
    }
}

void FilterD::control (Word note, Word fm) noexcept
{
    const Acc acc = pitchAcc (mpy (kbtWord, note) + mpy (fmaWord, fm));
    F = mv (expCoef (f0, acc));
    r2 = mv (mpy (r, r));
    const Acc b = -mpy (F, one - r);
    D = mv ((b >> 1) + hi (one - r)); // (1 - r)(1 - F/2)
}

MultimodeOut FilterD::processSample (Word x, Word note, Word fm) noexcept
{
    if ((count++ & 3) == 0)
        control (note, fm);
    const Acc a = hi (L) + mpy (B, F);
    Acc b = -mpy (D, B);
    const Word lp = mv (a);
    const Word y0 = mv (b);
    const Word y1 = mv (mpy (y0, y0));
    const Word c = mv (dsp24::wrap56 (mpy (y1, y0) * 512)); // cubic damping term
    b = rnd (hi (y0) + mpy (r2, c));
    b = 2 * b - a;
    b += mpy (gin, x);
    const Word hp = mv (b);
    b = hi (B) + mpy (F, hp);
    L = lp;
    B = mv (b);
    return { lp, B, hp };
}

// ---- FilterE ------------------------------------------------------------------------

FilterE::FilterE() noexcept
{
    initDefaults (values, params);
    setParam (frequency, values[frequency]);
}

void FilterE::setParam (Param p, int v) noexcept
{
    if (p < 0 || p >= numParams)
        return;
    values[p] = detail::clampRaw (v, params[p].maxValue);
    f0 = t::kSvfFreq[values[frequency]];
    kbtWord = detail::amount (values[kbt]);
    fma1 = detail::amount (values[freqMod1]);
    fma2 = detail::amount (values[freqMod2]);
    resma = detail::amount (values[resMod]);
    res = values[resonance] >= 127 ? 0x200000 : values[resonance] << 14; // v/512, 127 -> 0.25
    k = values[type] == 3 ? 0x400000 : 0x7eb852;                          // 0.5 (BR) or 0.99
}

FilterE::Word FilterE::word (Param p) const noexcept
{
    switch (p)
    {
        case frequency: return t::kSvfFreq[values[frequency]];
        case kbt: return detail::amount (values[kbt]);
        case freqMod1: return detail::amount (values[freqMod1]);
        case freqMod2: return detail::amount (values[freqMod2]);
        case resMod: return detail::amount (values[resMod]);
        case resonance: return values[resonance] >= 127 ? 0x200000 : values[resonance] << 14;
        default: return p >= 0 && p < numParams ? values[p] : 0;
    }
}

void FilterE::setWord (Param p, Word w) noexcept
{
    switch (p)
    {
        case frequency: f0 = w; break;
        case kbt: kbtWord = w; break;
        case freqMod1: fma1 = w; break;
        case freqMod2: fma2 = w; break;
        case resMod: resma = w; break;
        case resonance: res = w; break;
        default: break;
    }
}

dsp24::Word FilterE::processSample (Word x, Word note, Word fm1, Word fm2, Word resModIn) noexcept
{
    const int ty = values[type];
    const bool slope24 = values[slope] != 0;
    const Acc acc = pitchAcc (mpy (kbtWord, note) + mpy (fma1, fm1) + mpy (fma2, fm2));
    const Word R = mv ((hi (res) + mpy (resma, resModIn)) * 4);
    const Acc Facc = expCoef (f0, acc);
    const Word d = mv (hi (one) - mpy (k, R));
    const Acc F2 = Facc >> 1;
    const Word y0 = mv (F2);
    const Word F = mv (2 * F2);
    const Acc q0a = slope24 ? mpy (0x733333, d) : mpy (d, d); // 0.9 d (24 dB) or d^2 (12 dB)
    const Word q = mv (q0a - mpy (mv (q0a), y0));             // q0 (1 - F/2)

    // Section 1 (its output is used only with the 24 dB slope).
    Acc a = hi (L1) + mpy (F, B1);
    Acc b = 2 * -mpy (B1, q) - a + hi (x);
    const Word hp1 = mv (b);
    b = hi (B1) + mpy (hp1, F);
    L1 = mv (a);
    Acc sel = ty == 0 ? a : ty == 1 ? b : ty == 2 ? hi (hp1) : a + hi (hp1);
    B1 = mv (b);
    if (! slope24)
        sel = hi (x);
    const Word x0 = mv (sel >> 1);
    a = values[gainComp] ? mpy (d, x0) : hi (x0);

    // Section 2.
    b = hi (L2) + mpy (B2, F);
    a -= mpy (q, B2);
    const Word L2n = mv (b);
    a = 2 * a - b;
    const Word hp2 = mv (a);
    a = hi (B2) + mpy (F, hp2);
    const Acc o = ty == 0 ? b : ty == 1 ? a : ty == 2 ? hi (hp2) : b + hi (hp2);
    L2 = L2n;
    B2 = mv (a);
    return values[bypass] ? x : mv (o);
}

// ---- FilterF ------------------------------------------------------------------------

FilterF::FilterF() noexcept
{
    initDefaults (values, params);
    for (int i = 0; i < numParams; ++i)
        if (i != resonance)
            setParam (static_cast<Param> (i), values[static_cast<std::size_t> (i)]);
    setParam (resonance, values[resonance]);
    reset();
}

void FilterF::reset() noexcept
{
    s = {};
    fb = 0;
    G = one;
    count = 0;
}

void FilterF::setParam (Param p, int v) noexcept
{
    if (p < 0 || p >= numParams)
        return;
    values[p] = detail::clampRaw (v, params[p].maxValue);
    w0 = t::kLadderFreq[values[frequency]];
    kbtWord = detail::amount (values[kbt]);
    fma1 = detail::amount (values[freqMod1]);
    fma2 = detail::amount (values[freqMod2]);
    k = values[resonance] * 35090; // 0 .. 0.531
    if (p == resonance && values[resonance] >= 127)
        fb = 0x200000;             // 0.25 into the feedback state
}

void FilterF::setValue (Param p, int v) noexcept
{
    const Word keep = fb;
    setParam (p, v);
    fb = keep;
}

FilterF::Word FilterF::word (Param p) const noexcept
{
    switch (p)
    {
        case frequency: return t::kLadderFreq[values[frequency]];
        case kbt: return detail::amount (values[kbt]);
        case freqMod1: return detail::amount (values[freqMod1]);
        case freqMod2: return detail::amount (values[freqMod2]);
        case resonance: return values[resonance] * 35090;
        default: return p >= 0 && p < numParams ? values[p] : 0;
    }
}

void FilterF::setWord (Param p, Word w) noexcept
{
    switch (p)
    {
        case frequency: w0 = w; break;
        case kbt: kbtWord = w; break;
        case freqMod1: fma1 = w; break;
        case freqMod2: fma2 = w; break;
        case resonance: // the word, and 0.25 into the feedback state at 127
            k = w;
            if (w >= 127 * 35090)
                fb = 0x200000;
            break;
        default: break;
    }
}

void FilterF::control (Word note, Word fm1, Word fm2) noexcept
{
    const Acc acc = pitchAcc (mpy (kbtWord, note) + mpy (fma1, fm1) + mpy (fma2, fm2));
    const Acc Facc = expCoef (w0, acc);
    // G = max(1 - F + F^2/2 - F^3/6, 1/3), third-order Taylor of exp(-F).
    const Word x0 = mv (-Facc);
    Acc b = -Facc + hi (one);
    const Acc F2 = rnd (mpy (x0, x0)); // up to 1.0, kept as an accumulator
    b += F2 >> 1;
    const Word F3 = mv (rnd (detail::mulWide (F2 >> 24, x0)));
    b += mpy (F3, 0x155555);
    G = mv (std::max (b, hi (0x2aaaab)));
}

dsp24::Word FilterF::processSample (Word x, Word note, Word fm1, Word fm2) noexcept
{
    constexpr Word c39 = 0x320000, c13 = 0x10aaaa, c6 = 0x4ccccd;
    if ((count++ & 3) == 0)
        control (note, fm1, fm2);
    const Word u = mv (hi (x) - mpy (k, fb) * 8);
    const Word u2 = mv (mpy (u, u));
    const Word u3 = mv (mpy (u, u2));
    Acc a = rnd (mpy (c39, u) - mpy (c13, u3)); // 0.390625 (u - u^3/3)
    const Word sat = mv (a);
    a = a + mpy (G, s[0]) - mpy (sat, G);
    const Word v1 = mv (a);
    a += mpy (s[0], c6);
    const Word in2 = mv (a);
    a = a + mpy (s[1], G) - mpy (G, in2);
    const Word v2 = mv (a);
    a += mpy (c6, s[1]);
    const Word in3 = mv (a);
    a = a + mpy (s[2], G) - mpy (G, in3);
    const Word v3 = mv (a);
    a = a + mpy (s[3], G) - mpy (G, v3);
    const Word v4 = mv (a);
    s = { v1, v2, v3, v4 };
    if (values[bypass])
        return x; // feedback state frozen
    fb = v4;
    const int sl = values[slope];
    return sl == 0 ? in3 : sl == 1 ? v3 : v4;
}

// ---- EqShelving ---------------------------------------------------------------------

EqShelving::EqShelving() noexcept
{
    initDefaults (values, params);
    update();
}

void EqShelving::setParam (Param p, int v) noexcept
{
    if (p < 0 || p >= numParams)
        return;
    values[p] = detail::clampRaw (v, params[p].maxValue);
    update();
}

void EqShelving::update() noexcept
{
    tWord = t::kEqTan[values[freq]];
    gWord = t::kEqGain[values[gain]];
    lvl = t::kLevel[values[inputLevel]];
    coefficients();
}

EqShelving::Word EqShelving::word (Param p) const noexcept
{
    switch (p)
    {
        case freq: return t::kEqTan[values[freq]];
        case gain: return t::kEqGain[values[gain]];
        case inputLevel: return t::kLevel[values[inputLevel]];
        default: return p >= 0 && p < numParams ? values[p] : 0;
    }
}

// The parameter write computes the coefficients from the written word and the other
// parameter's current word.
void EqShelving::setWord (Param p, Word w) noexcept
{
    switch (p)
    {
        case freq: tWord = w; coefficients(); break;
        case gain: gWord = w; coefficients(); break;
        case inputLevel: lvl = w; break;
        default: break;
    }
}

// Coefficient setup.
void EqShelving::coefficients() noexcept
{
    const int64_t tn = tWord;
    const int64_t g = gWord;
    const int64_t v0 = g + 0x800000;
    int64_t cc;
    if (g > 0)
        cc = lawDiv (tn - 0x800000, tn + 0x800000);
    else if (values[shelving])
    {
        const int64_t tv = lawMul (tn, v0);
        cc = lawDiv (tv - 0x800000, tv + 0x800000);
    }
    else
        cc = lawDiv (tn - v0, tn + v0);
    c = static_cast<Word> (cc);
    g8 = static_cast<Word> (g >> 3);
}

dsp24::Word EqShelving::processSample (Word x) noexcept
{
    const Word xs = mv (mpy (x, lvl));
    Acc a = 2 * hi (h) + mpy (xs, c);
    const Word ap = mv (a);
    const Acc b = (hi (xs) - mpy (c, ap)) >> 1;
    a = values[shelving] ? hi (xs) - hi (ap) : hi (xs) + hi (ap);
    h = mv (b);
    a = mpy (mv (a), g8) * 4 + hi (xs);
    return values[bypass] ? xs : mv (a);
}

// ---- EqMid --------------------------------------------------------------------------

EqMid::EqMid() noexcept
{
    initDefaults (values, params);
    update();
    reset();
}

void EqMid::reset() noexcept
{
    s1 = s2 = 0;
    live = {};
    count = 0;
}

void EqMid::setParam (Param p, int v) noexcept
{
    if (p < 0 || p >= numParams)
        return;
    values[p] = detail::clampRaw (v, params[p].maxValue);
    update();
}

// Target coefficients.
void EqMid::update() noexcept
{
    const int64_t F = t::kEqSin[values[midFreq]];
    const int64_t g = t::kEqGain[values[gain]];
    const int bwv = values[bandwidth];
    const int64_t bw = bwv == 0 ? one : int64_t { 0x80 - bwv } << 16;
    const int64_t tt = 2 * lawMul (F, bw);
    const int64_t v0 = g + 0x800000;
    const int64_t cc = g > 0 ? lawDiv (tt - 0x800000, tt + 0x800000) : lawDiv (tt - v0, tt + v0);
    const int64_t k0 = (lawMul (F, F) - 0x800000) >> 1;
    target = { static_cast<Word> (k0), static_cast<Word> (-cc), static_cast<Word> (g >> 3) };
    lvl = t::kLevel[values[inputLevel]];
}

EqMid::Word EqMid::word (Param p) const noexcept
{
    return p == inputLevel ? t::kLevel[values[inputLevel]] : (p >= 0 && p < numParams ? values[p] : 0);
}

void EqMid::setWord (Param p, Word w) noexcept
{
    if (p == inputLevel)
        lvl = w;
}

dsp24::Word EqMid::processSample (Word x) noexcept
{
    if ((count++ & 3) == 0)
        for (std::size_t i = 0; i < 3; ++i) // coefficient glide
            live[i] = mv (mpy (live[i], 0x7f4000) + mpy (target[i], 0x00bfff));
    const Word k0 = live[0], k1 = live[1], g8 = live[2];
    const Word xs = mv (mpy (x, lvl));
    const Word B = mv (hi (k0) + mpy (k1, k0));
    const Word ap = mv (rnd (2 * hi (s1) + mpy (k1, xs)));
    s1 = mv (hi (s2) + mpy (xs, B) - mpy (B, ap));
    s2 = mv ((hi (xs) - mpy (ap, k1)) >> 1);
    const Acc a = mpy (mv (hi (xs) - hi (ap)), g8) * 4 + hi (xs);
    return values[bypass] ? xs : mv (a);
}

// ---- VocalFilter --------------------------------------------------------------------

VocalFilter::VocalFilter() noexcept
{
    initDefaults (values, params);
    update();
    reset();
}

void VocalFilter::reset() noexcept
{
    L = {};
    B = {};
    c0.fill (0x4ccccd);
    c1.fill (0x08c3f4);
    c2.fill (0x200000);
    count = 0;
}

void VocalFilter::setParam (Param p, int v) noexcept
{
    if (p < 0 || p >= numParams)
        return;
    values[p] = detail::clampRaw (v, params[p].maxValue);
    update();
}

// Parameter side: vowel rows, navigator and frequency offsets,
// q^2 from Resonance, Level / 2.
void VocalFilter::update() noexcept
{
    const int32_t* left = &t::kVowelFormants[8 * values[vowel1]];
    const int32_t* m = &t::kVowelFormants[8 * values[vowel2]];
    const int32_t* right = &t::kVowelFormants[8 * values[vowel3]];
    for (std::size_t i = 0; i < 8; ++i)
    {
        mid[i] = m[i];
        deltaLeft[i] = m[i] - left[i];
        deltaRight[i] = right[i] - m[i];
    }
    const auto bip = [] (int v) { return v >= 127 ? 0x100000 : (v << 14) - 0x100000; }; // (v-64)/512
    nav = bip (values[navigator]);
    freq = bip (values[frequency]);
    navma = detail::amount (values[navMod]);
    fma = detail::amount (values[freqMod]);
    const int64_t r = values[resonance] >= 127 ? 0x400000 : int64_t { values[resonance] } << 15;
    const int64_t q = 2 * (one - lawMul (r + 0x131745d, 0x2be72a));
    q2 = static_cast<Word> (lawMul (q, q));
    lvl2 = t::kLevel[values[level]] >> 1;
}

VocalFilter::Word VocalFilter::word (Param p) const noexcept
{
    const auto bip = [] (int v) { return v >= 127 ? 0x100000 : (v << 14) - 0x100000; };
    switch (p)
    {
        case level: return t::kLevel[values[level]];
        case navigator: return bip (values[navigator]);
        case frequency: return bip (values[frequency]);
        case resonance: return values[resonance] >= 127 ? 0x400000 : values[resonance] << 15;
        case navMod: return detail::amount (values[navMod]);
        case freqMod: return detail::amount (values[freqMod]);
        default: return p >= 0 && p < numParams ? values[p] : 0;
    }
}

void VocalFilter::setWord (Param p, Word w) noexcept
{
    switch (p)
    {
        case level: lvl2 = w >> 1; break;
        case navigator: nav = w; break;
        case frequency: freq = w; break;
        case resonance: // q = 2 (1 - 0.343 (r + 2.386)), q^2
        {
            const int64_t q = 2 * (one - lawMul (int64_t { w } + 0x131745d, 0x2be72a));
            q2 = static_cast<Word> (lawMul (q, q));
            break;
        }
        case navMod: navma = w; break;
        case freqMod: fma = w; break;
        default: break;
    }
}

void VocalFilter::control (Word navModIn, Word fmIn) noexcept
{
    // Frequency offset: +-32 semitones in 1/128 steps; n2 points 60 semitones above the
    // centre of the semitone table, so Frequency 64 gives the table coefficient.
    const Acc b = lim56 ((hi (freq) + mpy (fma, fmIn)) * 8);
    const Acc a1 = std::clamp<Acc> (b >> 25, dsp24::wordMin, dsp24::wordMax);
    const int semi = static_cast<int> (a1 >> 17);
    const int fine = static_cast<int> ((a1 >> 10) & 127);
    const Word M = mv (mpy (t::kExpFine[fine], t::kExpSemitone[semi + 60 + 128]));
    // Navigator: linear morph between vowel 1 (n = -1), 2 (0) and 3 (+1).
    const Acc a = hi (nav) + mpy (navma, navModIn);
    const auto& d = a >= 0 ? deltaRight : deltaLeft;
    const Word n = mv (a * 8);
    for (std::size_t i = 0; i < 4; ++i)
    {
        const Word f = mv (hi (mid[2 * i]) + detail::mulWide (d[2 * i], n));
        const Word g = mv (hi (mid[2 * i + 1]) + detail::mulWide (d[2 * i + 1], n));
        c0[i] = q2;
        c1[i] = mv (mpy (f, M) * 128);
        c2[i] = mv (mpy (lvl2, g));
    }
}

dsp24::Word VocalFilter::processSample (Word x, Word navModIn, Word fmIn) noexcept
{
    if ((count++ & 3) == 0)
        control (navModIn, fmIn);
    Acc acc = 0;
    for (std::size_t i = 0; i < 4; ++i)
    {
        const Acc b = hi (L[i]) + mpy (c1[i], B[i]);              // lowpass
        const Word hp = mv (-mpy (c0[i], B[i]) - b + mpy (c2[i], x));
        const Acc a = hi (B[i]) + mpy (c1[i], hp);                // bandpass
        L[i] = mv (b);
        acc = i == 0 ? b : hi (mv (acc)) + a;
        B[i] = mv (a);
    }
    return mv (acc);
}
} // namespace syd
