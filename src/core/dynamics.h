// Dynamics and gain modules of the Nord Modular G1 in 24-bit fixed point:
// Compressor (type 21), Expander/Gate (type 105), the Amplifier (type 81) and LevMult
// (type 111) gain laws.
// Tested sample for sample against tests/vectors/voice_output
// (tests/voice_output_tests.cpp).
//
// All three run at 96 kHz, one call per sample. Parameters are raw Nord values and take
// effect from the next sample. Inputs must be 24-bit words (-0x800000..0x7fffff).
// Real-time safe: fixed-size state, no allocation, no locks, no I/O.
#pragma once

#include "core/module_params.h"

#include <array>

namespace syd
{
// Compressor (type 21): stereo peak detector with instant attack, log-domain gain
// computer with hard knee, makeup from Ref Level, limiter sharing the gain path.
class Compressor
{
public:
    using Word = dsp24::Word;

    enum Param { attack, release, threshold, ratio, refLevel, limiter, scActive, scMonitor, bypass, numParams };
    static constexpr std::array<ParamInfo, numParams> params { {
        { "Attack", 127, 0 },
        { "Release", 127, 20 },
        { "Threshold", 42, 20 },   // v - 30 dB, 42 = Off
        { "Ratio", 66, 20 },
        { "Ref Level", 42, 30 },   // v - 30 dB
        { "Limiter", 24, 12 },     // v - 12 dB, 24 = Off
        { "SC Active", 1, 0 },
        { "SC Monitor", 1, 0 },
        { "Bypass", 1, 0 },
    } };

    Compressor() noexcept;

    void setParam (Param p, int value) noexcept; // clamped to 0..max
    int param (Param p) const noexcept { return values[p]; }
    // The parameter word for p from the whole value, and its write (the
    // parameter ramp, core/param_ramp.h; Attack and Release are ramped).
    Word word (Param p) const noexcept;
    void setWord (Param p, Word w) noexcept;

    // State as after loading a patch, parameters kept.
    void reset() noexcept;

    // One 96 kHz sample. side is the side-chain input (unconnected = 0).
    StereoWord processSample (Word left, Word right, Word side = 0) noexcept;

    // Limiter LED flag word: starts at 1 and is cleared on every sample where the
    // limiter envelope is above the compressor gain reduction. (The part that reads
    // and re-arms it is not modelled.)
    Word limiterFlag() const noexcept { return ledFlag; }
    int makeupTenthDb() const noexcept { return makeupTenths; }
    Word gainReduction() const noexcept { return gr; } // smoothed GR, 1.0 = 16 octaves

private:
    void writeGainComputer() noexcept;

    std::array<int, numParams> values {};
    // Parameter words.
    Word negAttack = 0, negRelease = 0;
    Word thresholdWord = 0, limiterWord = 0;
    Word slopeWord = 0, makeupWord = 0; // slope 1 - 1/R, makeup
    int makeupTenths = 0;
    // State.
    Word env = 0, gr = 0, ledFlag = 1, limEnv = 0;
};

// Expander/Gate (type 105): downward expander below Threshold plus a gate below Gate
// with hold. Same detector and gain computer as the Compressor.
class Expander
{
public:
    using Word = dsp24::Word;

    enum Param { attack, release, threshold, ratio, gate, gateHold, scActive, scMonitor, bypass, numParams };
    static constexpr std::array<ParamInfo, numParams> params { {
        { "Attack", 127, 0 },
        { "Release", 127, 20 },
        { "Threshold", 84, 24 },   // 0 = Off, else v - 84 dB
        { "Ratio", 66, 20 },
        { "Gate", 72, 0 },         // 0 = Off, else v - 84 dB
        { "Gate Hold", 127, 0 },   // 0 = one sample, else v * 384 samples
        { "SC Active", 1, 0 },
        { "SC Monitor", 1, 0 },
        { "Bypass", 1, 0 },
    } };

    Expander() noexcept;

    void setParam (Param p, int value) noexcept;
    int param (Param p) const noexcept { return values[p]; }
    // The parameter word for p from the whole value, and its write (the
    // parameter ramp, core/param_ramp.h; Attack and Release are ramped).
    Word word (Param p) const noexcept;
    void setWord (Param p, Word w) noexcept;
    void reset() noexcept;

    StereoWord processSample (Word left, Word right, Word side = 0) noexcept;

    // LED flag word, as Compressor::limiterFlag (cleared when the gate envelope is
    // above the expander gain reduction).
    Word gateFlag() const noexcept { return ledFlag; }

private:
    std::array<int, numParams> values {};
    Word negAttack = 0, negRelease = 0;
    Word holdSamples = 1;
    Word ratioWord = 0, thresholdWord = 0, gateWord = 0;
    Word env = 0, holdCounter = 0, gr = 0, ledFlag = 1, gateEnv = 0;
};

// Amplifier (type 81): out = in * 4 w / 2^23, saturated; w from the gain table
// (x0.25 at 0, x1 at 64, about x4 at 127).
class Amplifier
{
public:
    using Word = dsp24::Word;

    enum Param { gain, numParams };
    static constexpr std::array<ParamInfo, numParams> params { { { "Gain", 127, 64 } } };

    Amplifier() noexcept { setParam (gain, 64); }
    void setParam (Param p, int value) noexcept;
    int param (Param) const noexcept { return value; }

    static Word gainWord (int value) noexcept; // table word for 0..127 (clamped)
    static Word apply (Word in, Word gainWord) noexcept
    {
        return dsp24::accToWord (dsp24::asl (dsp24::mpy (gainWord, in), 2));
    }
    Word processSample (Word in) const noexcept { return apply (in, g); }

private:
    int value = 64;
    Word g = 0;
};

// LevMult (type 111): out = in * curve(Gain), no shift, saturated. Polarity 1 =
// unipolar (gain 0..1, the level curve row v), 0 = bipolar (64 = 0). It uses the same
// level curve rows as kLevel.
class LevMult
{
public:
    using Word = dsp24::Word;

    LevMult() noexcept { set (64, 0); }
    void set (int gain, int polarity) noexcept;
    static Word gainWord (int gain, int polarity) noexcept;
    static Word apply (Word in, Word gainWord) noexcept { return dsp24::accToWord (dsp24::mpy (gainWord, in)); }
    Word processSample (Word in) const noexcept { return apply (in, g); }

private:
    Word g = 0;
};
} // namespace syd
