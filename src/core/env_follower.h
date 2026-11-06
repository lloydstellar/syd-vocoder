// Nord Modular G1 detector modules used by the unvoiced switch (C8) and the
// voice envelope follower (C6), in 24-bit fixed point:
//   EnvFollower (type 71): peak stage with a fixed 40 ms release, then an attack/release
//     one-pole, at 96 kHz.
//   Smooth (type 39): one-pole lowpass on a control signal at 24 kHz.
//   CompareAB (type 89): 64 units when A >= B, else 0, at 24 kHz, no hysteresis.
// Each is tested against tests/vectors/carrier (tests/carrier_tests.cpp). Coefficients
// are the lookup tables in carrier_tables.inc.
//
// Real-time safe: fixed-size state, no allocation, no locks, no I/O.
#pragma once

#include "core/dsp24.h"

namespace syd
{
class EnvFollower
{
public:
    using Word = dsp24::Word;

    EnvFollower() noexcept { setParams (0, 20); }
    // Attack 0..127 (0 = instant), Release 0..127 (raw Nord values).
    void setParams (int attack, int release) noexcept;
    void setAttack (int attack) noexcept;
    void setRelease (int release) noexcept;
    // The Attack (release = false) or Release word for the whole value,
    // and its write (the parameter ramp, core/param_ramp.h).
    Word word (bool release) const noexcept;
    void setWord (bool release, Word w) noexcept;
    void reset() noexcept { peak = 0; env = 0; }
    // One 96 kHz sample. Returns the envelope (0 .. 1.0 for a full-scale input).
    Word processSample (Word in) noexcept;
    Word value() const noexcept { return env; }

private:
    Word x0 = 0, x1 = 0, x2 = 0; // negated coefficients: peak release, attack, release
    Word peak = 0, env = 0; // peak stage, envelope
    int attackValue = 0, releaseValue = 20;
};

class Smooth
{
public:
    using Word = dsp24::Word;

    Smooth() noexcept { setTime (64); }
    void setTime (int time) noexcept; // 0 = 500 Hz .. 127 = 0.5 Hz (0 passes the input)
    // The Time word and its write (the ramp, core/param_ramp.h).
    Word word() const noexcept;
    void setWord (Word w) noexcept { k = w; }
    void reset() noexcept { state = 0; }
    Word tick (Word in) noexcept; // one 24 kHz tick

private:
    Word k = 0, state = 0;
    int timeValue = 64;
};

struct CompareAB
{
    // One 24 kHz tick: logic high (0x200000) when a >= b.
    static constexpr dsp24::Word tick (dsp24::Word a, dsp24::Word b) noexcept { return b > a ? 0 : 0x200000; }
};
} // namespace syd
