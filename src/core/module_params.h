// Small shared types for the Nord module ports in dynamics.h, filters.h and effects.h.
#pragma once

#include "core/dsp24.h"

namespace syd
{
// A Nord parameter as stored in a patch: raw value 0..maxValue.
struct ParamInfo
{
    const char* name; // parameter name, as used in the test vectors (tests/vectors)
    int maxValue;
    int defaultValue; // the module's default value
};

struct StereoWord
{
    dsp24::Word left = 0, right = 0;
};

namespace detail
{
// Clamp a raw parameter value to 0..maxValue.
constexpr int clampRaw (int v, int maxValue) noexcept { return v < 0 ? 0 : (v > maxValue ? maxValue : v); }

// Shift an accumulator left without wrapping (no wrap can occur
// where these are used; the values stay far below 2^63).
constexpr dsp24::Acc shl (dsp24::Acc a, int n) noexcept
{
    return static_cast<dsp24::Acc> (static_cast<uint64_t> (a) << n);
}

// Fractional product of two values that may lie outside the 24-bit word range
// (for example 1.0 = 2^23 after a rounding), in accumulator units of 2^-47.
constexpr dsp24::Acc mulWide (int64_t x, int64_t y) noexcept { return x * y * 2; }

// "Amount" parameters (KBT, MA knobs, chorus Amount, phaser Depth): v << 16, 127 -> 0x7fffff.
constexpr dsp24::Word amount (int v) noexcept { return v >= 127 ? dsp24::wordMax : v << 16; }
} // namespace detail
} // namespace syd
