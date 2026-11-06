// Fixed-point arithmetic as on the Motorola DSP56303 chip that the Nord Modular G1 runs on.
//
// Words are signed 24-bit fractions (Q23) held in int32_t. Accumulators are 56-bit
// (8-bit extension, 24-bit high word, 24-bit low word) held in int64_t, in units of 2^-47.
//
// The functions model the chip's multiply, accumulate, shift, rounding and saturation
// rules. Their behaviour is fixed by the test vectors (tests/vectors/dsp24.txt,
// tests/core_tests.cpp); keep it identical so the blocks stay sample-exact.
#pragma once

#include <cstdint>

namespace syd::dsp24
{
using Word = int32_t; // signed 24-bit value, -0x800000 .. 0x7fffff
using Acc = int64_t;  // signed 56-bit value

constexpr Word wordMin = -0x800000;
constexpr Word wordMax = 0x7fffff;
constexpr double q23 = 8388608.0; // 2^23

// Sign-extend a raw 24-bit value: the low 24 bits of w as a signed number. Written as
// a shift up and an arithmetic shift down (two instructions; C++20 defines both the
// modular conversion and the arithmetic right shift), the same value as masking with
// 0xffffff and subtracting 2^24 when bit 23 is set.
constexpr Word sext24 (int64_t w) noexcept
{
    return static_cast<Word> (static_cast<int64_t> (static_cast<uint64_t> (w) << 40) >> 40);
}

// Two's complement wrap of a 56-bit accumulator (the DSP never traps on overflow):
// the low 56 bits as a signed number, by the same two shifts.
constexpr Acc wrap56 (Acc acc) noexcept
{
    return static_cast<Acc> (static_cast<uint64_t> (acc) << 8) >> 8;
}

// float -> 24-bit word, round to nearest, saturate (what a table generator does).
Word toWord (double x) noexcept;

// 24-bit word -> float.
constexpr double fromWord (Word w) noexcept { return static_cast<double> (sext24 (w)) / q23; }

// `move x:..,a` / `tfr x0,a`: word into a1, a0 = 0, a2 = sign extension.
constexpr Acc accFromWord (Word w) noexcept { return static_cast<Acc> (sext24 (w)) * (Acc { 1 } << 24); }

// mpy x,y,a: exact fractional product.
constexpr Acc mpy (Word x, Word y) noexcept
{
    return (static_cast<Acc> (sext24 (x)) * static_cast<Acc> (sext24 (y))) * 2;
}

// mac x,y,a (neg = true: mac -x,y,a). The result wraps at 56 bits.
constexpr Acc mac (Acc acc, Word x, Word y, bool neg = false) noexcept
{
    const Acc p = mpy (x, y);
    return wrap56 (neg ? acc - p : acc + p);
}

constexpr Acc asl (Acc acc, int n = 1) noexcept { return wrap56 (static_cast<Acc> (static_cast<uint64_t> (acc) << n)); }
constexpr Acc asr (Acc acc, int n = 1) noexcept { return acc >> n; } // arithmetic, floor

// True when the accumulator does not fit in 48 bits (a2 is not a sign extension of a1).
constexpr bool accOverflows (Acc acc) noexcept
{
    return ! (-(Acc { 1 } << 47) <= acc && acc < (Acc { 1 } << 47));
}

// `move a,x:..` / `move a,x0`: limiter (saturate), then a1 (truncation toward -inf).
constexpr Word accToWord (Acc acc) noexcept
{
    if (acc >= (Acc { 1 } << 47))
        return wordMax;
    if (acc < -(Acc { 1 } << 47))
        return wordMin;
    return static_cast<Word> (acc >> 24);
}

// `move a,a`: limit, then a0 = 0.
constexpr Acc accLimit (Acc acc) noexcept { return accFromWord (accToWord (acc)); }

// Convergent rounding to a1 (rnd, and the R in mpyr/macr). Returns an accumulator.
constexpr Acc rnd (Acc acc) noexcept
{
    const Acc low = acc & 0xffffff;
    Acc up = acc >> 24;
    if (low > 0x800000 || (low == 0x800000 && (up & 1)))
        ++up;
    return wrap56 (up * (Acc { 1 } << 24));
}

constexpr Acc mpyr (Word x, Word y) noexcept { return rnd (mpy (x, y)); }
constexpr Acc macr (Acc acc, Word x, Word y, bool neg = false) noexcept { return rnd (mac (acc, x, y, neg)); }

constexpr Acc accAbs (Acc acc) noexcept { return wrap56 (acc < 0 ? -acc : acc); }

// maxm a,b: b = a if |a| >= |b|.
constexpr Acc maxm (Acc a, Acc b) noexcept
{
    const Acc aa = a < 0 ? -a : a;
    const Acc ab = b < 0 ? -b : b;
    return aa >= ab ? a : b;
}
} // namespace syd::dsp24
