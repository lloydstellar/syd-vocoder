// Shared pieces of the Nord Modular G1 oscillators in 24-bit fixed point: parameter
// words, the anti-aliased saw and pulse kernels, the sine polynomial and the triangle
// fold.
//
// Value conventions: words are Q23 in int32_t, accumulators are 56-bit values in units
// of 2^-47 in int64_t. Where no 56-bit wrap is needed, these functions do not wrap
// (the values stay far below 2^63).
#pragma once

#include "core/carrier_tables.h"
#include "core/dsp24.h"
#include "core/osc_a.h"
#include "core/synth_tables.h"

#include <cstdint>

namespace syd::osck
{
using dsp24::Acc;
using dsp24::Word;

constexpr Word one = dsp24::wordMax; // 0x7fffff
constexpr Word ampUnconnected = 0x200000; // unconnected AM input: 0.25
constexpr Word pwLimit = 0x7D70A4;        // 0.98, pulse width limit
constexpr Acc accMinusOne = Acc { 1 } << 47; // 1.0

// Exact fractional product, as the DSP56303 multiplier.
constexpr Acc mul (Acc x, Acc y) noexcept { return x * y * 2; }
// Word into an accumulator.
constexpr Acc acc (Acc w) noexcept { return w * (Acc { 1 } << 24); }
// Accumulator read as a 24-bit source with limiting.
constexpr Word lim (Acc a) noexcept { return dsp24::accToWord (a); }
// Raw a1, no limiting, wraps.
constexpr Word a1 (Acc a) noexcept { return dsp24::sext24 (a >> 24); }
constexpr Acc s56 (Acc a) noexcept { return dsp24::wrap56 (a); }
// 56-bit a << n, without signed overflow.
constexpr Acc shl56 (Acc a, int n) noexcept { return dsp24::asl (a, n); }
constexpr Acc absAcc (Acc a) noexcept { return a < 0 ? -a : a; }

// Convergent rounding to a1 (no 56-bit wrap).
constexpr Acc rnd (Acc a) noexcept
{
    a += 0x800000;
    if ((a & 0xffffff) == 0)
        a &= ~(Acc { 1 } << 24);
    return a & ~Acc { 0xffffff };
}

// 'steps' non-restoring division steps of den into accumulator num with carry c0.
Acc divN (Acc num, Word den, int steps, int c0 = 0) noexcept;

// ---- parameter words ------------------------------------------------------------------
// Fixed-point multiply of the parameter laws: (a b >> 24) << 1.
constexpr int64_t lawMul (int64_t a, int64_t b) noexcept { return ((a * b) >> 24) * 2; }
constexpr int clamp127 (int v) noexcept { return v < 0 ? 0 : (v > 127 ? 127 : v); }

// KBT, PW MA, shape MA: v/128, 127 -> 0x7fffff.
constexpr Word linWord (int v) noexcept { return v >= 127 ? one : clamp127 (v) << 16; }
// OscA/OscSlvB pulse width: v/512 - 1/8, 127 -> +1/8.
constexpr Word pwWord (int v) noexcept { return v >= 127 ? 0x100000 : (clamp127 (v) << 14) - 0x100000; }
// Pitch MA, FM amount, SineBank level: the level curve kModAmount[v] (entry 32 v of
// the full curve).
constexpr Word modAmountWord (int v) noexcept { return carrier_tables::kModAmount[clamp127 (v)]; }
// Frequency factor F at master tune 0.
constexpr Word coarseFineWord (int coarse, int fine) noexcept
{
    const int64_t r = lawMul (synth_tables::kCoarseFreq[clamp127 (coarse)], 2 * int64_t { synth_tables::kFineTune[clamp127 (fine)] });
    return static_cast<Word> (lawMul (r, synth_tables::kMasterTune0[0]));
}
// Slave ratio word; 64/64 = 0x010000 = 1/128.
constexpr Word detuneWord (int detune, int fine) noexcept
{
    return static_cast<Word> (lawMul (synth_tables::kFineTune[clamp127 (fine)], carrier_tables::kDetune[clamp127 (detune)]));
}

// ---- DSP kernels -----------------------------------------------------------------------
// E = 2^(s/12) / 128 from the modulation sum before the final shift.
inline Word pitchExp (Acc a) noexcept { return OscA::pitchExp (a); }

// Rising zero crossing of a sync input.
constexpr bool syncTrigger (Word old, Word cur) noexcept
{
    const Acc p = -mul (old, cur);
    return p >= 0 && cur > 0;
}

// 2|p| - 1 as a 56-bit value.
constexpr Acc triOf (Word p) noexcept { return 2 * absAcc (acc (p)) - accMinusOne; }

// OscA/OscB/OscC sine polynomial on t in [-1, 1], rounded.
// Also the LFO sine (same coefficients and order).
constexpr Acc sinePoly (Word t) noexcept
{
    constexpr Word c1 = 0x648035, c3 = 0xADD4D5 - 0x1000000, c5 = 0x092AA9;
    const Word t2 = lim (mul (t, t));
    Acc b = mul (t, c1);
    const Word t3 = lim (mul (t2, t));
    b = b * 2;
    const Word t5 = lim (mul (t2, t3));
    b += mul (t3, c3);
    return rnd (b + mul (t5, c5));
}

// One output sample of the anti-aliased saw. s: stored phase,
// updated; inc: half step. sync/reset: phase reset; inc56: the 56-bit increment that
// OscSlvC adds instead of acc(inc) (pass useInc56 = true). Returns the pair sum.
Acc sawStep (Word& s, Word inc, bool sync = false, Word reset = 0, bool useInc56 = false, Acc inc56 = 0) noexcept;

// One output sample of the anti-aliased, DC-free pulse.
Acc pulseStep (Word& s, Word inc, Word pw, Word amp = one, bool sync = false, Word reset = one) noexcept;

// OscA/OscB output stage: returns out and updates the state y4.
constexpr Word tailBox (Acc pair, Word& y4, bool shiftUp) noexcept
{
    Acc b = shiftUp ? shl56 (pair, 1) : pair;
    b = b >> 2;
    const Acc outAcc = acc (y4) + b;
    y4 = lim (b);
    return lim (outAcc >> 2);
}

// Four-point triangle with the 8-tap average (OscA/OscB triangle and sine).
// s: phase, y: averaging state; h: quarter step. Returns the output word.
Word triangleStep (Word& s, Word& y, Word h, bool sync = false) noexcept;

// Two sines from two triangles with this truncation order,
// coefficients c5, c3, c1.
struct AccPair
{
    Acc a, b;
};
constexpr AccPair twoSines (Word ta, Word tb, Word c5, Word c3, Word c1) noexcept
{
    const Word ta2 = lim (mul (ta, ta));
    const Word tb2 = lim (mul (tb, tb));
    const Word ta3 = lim (mul (ta2, ta));
    const Word tb3 = lim (mul (tb, tb2));
    const Word ta5 = lim (mul (ta3, ta2));
    const Word tb5 = lim (mul (tb3, tb2));
    return { mul (ta5, c5) + mul (c3, ta3) + mul (c1, ta), mul (tb5, c5) + mul (tb3, c3) + mul (tb, c1) };
}
// Half-scale sine coefficients c5, c3, c1.
constexpr Word sineHalfC5 = 0x049554, sineHalfC3 = 0xD6EA6B - 0x1000000, sineHalfC1 = 0x648035;
} // namespace syd::osck
