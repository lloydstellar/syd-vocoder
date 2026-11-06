// Noise Generator (Nord Modular G1 module type 31) in 24-bit fixed point. Tested sample
// for sample against tests/vectors/carrier (tests/carrier_tests.cpp).
//
// 24-bit Galois LFSR (shift left, xor 0xD71D87 when the bit shifted out is 1), one-pole
// lowpass y = k y + (1 - k)/4 r, output y (1 + 128 v^3 / 2^23).
// Rate: 96 kHz. Real-time safe: fixed-size state, no allocation, no locks, no I/O.
#pragma once

#include "core/dsp24.h"

namespace syd
{
class Noise
{
public:
    using Word = dsp24::Word;
    static constexpr uint32_t lfsrMask = 0xD71D87; // LFSR feedback mask

    Noise() noexcept { setColor (0); }

    // Color 0..127 (0 = white, 127 = 12 Hz lowpass). Keeps the filter state.
    void setColor (int color) noexcept;
    // The Color word (the raw value; the filter words are derived from it) and its write,
    // for the parameter ramp (core/param_ramp.h).
    Word colorWord() const noexcept { return color; }
    void setColorWord (Word w) noexcept;
    // LFSR seed (a random word on the Nord; low 24 bits used) and
    // filter state 0. A zero seed gives silence, as on the DSP.
    void reset (uint32_t seed) noexcept;
    Word processSample() noexcept;

private:
    uint32_t lfsr = 0x123456; // unsigned 24 bits
    Word y1 = 0;              // filter state
    Word x1 = 0, x2 = 0, x3 = 0;
    int color = 0;
};
} // namespace syd
